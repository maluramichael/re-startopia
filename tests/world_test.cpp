#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <tuple>

#include <re/test.h>

#include "core/archive.h"
#include "platform.h"
#include "world/cv.h"
#include "world/mission_run.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

void write(const std::string& path, const char* text) {
    std::ofstream(path, std::ios::binary) << text;
}

// A game folder with made-up class data for nine rooms; mission 1 makes the node's energy dearer.
std::string made_up_game() {
    const std::string dir = temp_folder() + "startopia_world";
    for (const char* sub : {"", "/missions", "/missions/00", "/missions/01"}) make_folder(dir + sub);
    write(
        dir + "/missions/00/Class Data In00.txt",
        "// comment\r\n[ROOM Collector]\r\nRunningCostPerMapSquare = -100\r\nCostToBuild = 50000\r\n"
        "[ROOM Collector Node]\r\nRunningCostPerMapSquare = -5000\r\n"
        "[ROOM Cargo Bay]\r\nRunningCostPerMapSquare = 100\r\n"
        "[ROOM Port]\r\nRunningCostPerMapSquare = 1\r\n[ROOM Charger]\r\nRunningCostPerMapSquare = 0\r\n"
        "[ROOM Vendor]\r\nRunningCostPerMapSquare = 50\r\nRecycleValue = 1250\r\n[PEEP Scutter]\r\nRecycleValue = "
        "250\r\n[ROOM Lavotron]\r\nRunningCostPerMapSquare = 50\r\n"
        "[ROOM Recycler]\r\nRunningCostPerMapSquare = 1\r\n"
        "[ROOM Berth]\r\nRunningCostPerMapSquare = 50\r\nCostToAddDoor = 400\r\n"
        "[FURN Bunk]\r\nCostToBuyFurniture = 500\r\nRecycleValue = 125\r\n[DISEASE Cold]\r\nContagion = 5.000000\r\n");
    write(dir + "/missions/00/build changers in00.txt",
          "BUILD MODIFIER DATA\r\nBUILD SLONGS:\r\n"
          "COLLECTOR_NODE_SPEND          What a node takes: each time.          25\r\n"
          "COLLECTOR_NODE_STORE                                                 30\r\n"
          "CARGO_BASIC_RRP_0001                                              1000\r\n"
          "CARGO_BUILD_GENERIC_PERCENT                                         75\r\n"
          "ROOM_MIN_SIZE     Smallest a room is allowed to be                    3\r\n"
          "ROOM_MAX_SIZE     Largest a room is allowed to be                    16\r\n"
          "FURNITURE_DETERIORATION_FIX_RATE                                     10\r\n"
          "FURNITURE_DETERIORATION_FIXIT   Point when they are repaired      16000\r\n"
          "FURNITURE_DETERIORATION_RATE    Added with every use                  2\r\n"
          "SCUTTER_BATTERY_SIZE                                              10000\r\n"
          "SCUTTER_BATTERY_LOW                                                 0.5\r\n"
          "SCUTTER_FIXEDNESS_LOW                                               0.3\r\n"
          "SCUTTER_CHARGE_COST                                                 200\r\n"
          "ROOM_ENERGY_USE_COST_0005                                            50\r\n"
          "ROOM_ENERGY_USE_COST_0013                                            50\r\n"
          "ROOM_ENERGY_USE_COST_0024                                            20\r\n"
          "ROOM_AVERAGE_USE_COUNT_0024                                          15\r\n"
          "PLAYER_1_SEGMENT                                                      0\r\n"
          "SEGMENT_FROM_SCRATCH_COST                                           100\r\n"
          "PEEP_COST_HIRE_SCALER                                                25\r\n");
    write(dir + "/missions/00/moods in00.txt",
          "MOOD_AT_BIRTH: at the start\r\n10000 10000 10000 10000 10000 (Scutter)\r\n"
          "MOOD_INC_DEFAULT: every second\r\nmind body soul love nour\r\n0\t-1\t0\t0\t-2\t0\t0\t0\t0\t(Scutter)\r\n"
          "0 0 0 0 0 (wheel scutter)\r\nMOOD_INC_TRAPPED: elsewhere\r\n0 -9 0 0 -9 (Scutter)\r\n");
    // A salt hog, mind body soul love nourishment sleep fun toilet drunkenness; "TESTS:" is no block of its own.
    std::ofstream(dir + "/missions/00/moods in00.txt", std::ios::binary | std::ios::app)
        << "MOOD_AT_BIRTH: at the start\r\n9000 9000 9000 9000 6100 6200 9000 6050 0 (Salt hog)\r\n"
           "MOOD_AT_BIRTH2: at least\r\n9000 9000 9000 9000 6100 6200 9000 6050 0 (Salt hog)\r\n"
           "MOOD_INC_DEFAULT: every second\r\nTESTS: mind\r\n0 0 0 0 -10 -10 0 -10 0 (Salt hog)\r\n"
           "MOOD_INC_LAVOTRONING: on it\r\n0 0 0 0 0 0 0 500 0 (Salt hog)\r\n"
           "MOOD_INC_RESTING: asleep\r\n0 0 0 0 0 100 0 0 0 (Salt hog)\r\n"
           "MOOD_INC_USE_VENDING_MACHINE_CHEAP: a meal\r\n0 0 0 0 5000 0 0 -1000 0 (Salt hog)\r\n"
           "MOOD_INC_WORK: at work\r\n0 0 0 0 0 0 1 0 0 (Salt hog)\r\n"
           "MOOD_HIRED:\r\n500 0 0 0 0 0 0 0 0 (Salt hog)\r\n"
           "MOOD_INC_UNDERRANKED:\r\n0 0 0 0 0 0 -3 0 0 (Salt hog)\r\n"
           "MOOD_FIRED:\r\n-7000 0 0 0 0 0 0 0 0 (Salt hog)\r\n"
           "MOOD_UNABLE_TO_LEAVE:\r\n0 0 -10 0 0 0 0 0 0 (Salt hog)\r\n"
           "MOOD_GONE_FOR_A_PISS:\r\n-2000 0 0 0 0 0 0 5000 0 (Salt hog)\r\n"
           "CUTOFF_BURSTING:\r\n6000 (Salt hog)\r\nCUTOFF_UNDERNOURISHED:\r\n6000 (Salt hog)\r\n"
           "CUTOFF_TIRED:\r\n6000 (Salt hog)\r\nCUTOFF_ILLNESS:\r\n3000 (Salt hog)\r\nCUTOFF_DIE:\r\n10 (Salt "
           "hog)\r\nCUTOFF_LEAVE:\r\n10 (Salt hog)\r\n"
           "CUTOFF_MUSTGO:\r\n10 (Salt hog)\r\nPOOREST:\r\n400 (Salt hog)\r\nRICHEST:\r\n500 (Salt hog)\r\n";
    for (const char* bad : {"BODY", "FUN", "LOVE", "NOURISH", "SLEEP", "SOUL", "TOILET"})
        std::ofstream(dir + "/missions/00/moods in00.txt", std::ios::binary | std::ios::app)
            << "CUTOFF_BAD_" << bad << ":\r\n3000 (Salt hog)\r\nMOOD_BAD_" << bad
            << ":\r\n-1 0 0 0 0 0 0 0 0 (Salt hog)\r\n";
    write(dir + "/missions/01/build changers in01.txt", "COLLECTOR_NODE_SPEND   40\r\n");
    return dir;
}

// Collector and node where mission 1 has them.
MissionStart two_rooms(int energy) {
    MissionStart start;
    start.energy = energy;
    start.rooms = {{"collector", 2, 13, Deck::kSub, 1}, {"collector_node", 12, 15, Deck::kSub, 0}};
    return start;
}

void steps(World& world, int rounds) {
    for (int i = 0; i < rounds; ++i) world.step();
}

// A scuzzer out of a crate on that cell.
void add_scuzzer(World& world, int x, int y) {
    world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
    check(world.unpack(world.buffer.size() - 1, x, y, Deck::kSub, 0), "a scuzzer unpacked");
}

// Steps until the condition holds; how long it took, -1 if it never did.
template <class Condition>
int rounds_until(World& world, const Condition& holds, int most = 2000) {
    for (int i = 0; i <= most; ++i, world.step())
        if (holds()) return i;
    return -1;
}

int battery_after(const std::string& dir, int rounds) {
    MissionStart start = two_rooms(1000);
    World world(dir, 1, start);
    add_scuzzer(world, 8, 20);
    steps(world, rounds);
    return world.scuzzers()[0].battery * 100000 + world.scuzzers()[0].condition;
}

bool same(const World& a, const World& b) {
    const auto energy = [](const World& w) {
        return std::make_tuple(w.round(), w.energy.stored, w.energy.available, w.energy.demand, w.energy.supply);
    };
    if (energy(a) != energy(b) || a.rooms().size() != b.rooms().size()) return false;
    for (size_t i = 0; i < a.rooms().size(); ++i) {
        const Room &x = a.rooms()[i], &y = b.rooms()[i];
        if (std::tie(x.switched_on, x.power, x.priority, x.countdown) !=
            std::tie(y.switched_on, y.power, y.priority, y.countdown))
            return false;
    }
    return true;
}

}  // namespace

// The shapes of the exe's table (0x412CF0): which cells a piece takes beside its own, the cell where its user stands
// among them.
RE_TEST(world_furniture_takes_the_cells_of_the_exes_shapes) {
    using Cells = std::vector<std::array<int, 2>>;
    const auto sorted = [](Cells cells) {
        std::sort(cells.begin(), cells.end());
        return cells;
    };
    const auto block = [&](int x0, int y0, int x1, int y1) {
        Cells cells;
        for (int x = x0; x <= x1; ++x)
            for (int y = y0; y <= y1; ++y) cells.push_back({x, y});
        return cells;
    };
    const auto takes = [&](const Fitting& piece) { return sorted(fitting_cells(piece)); };
    for (const char* type : {"lab_bench", "workstation", "microscope", "matter_replicator"}) {
        check(takes({type, 5, 5, 0}) == block(5, 5, 5, 6), "a bench or machine and the cell before it");
        check(takes({type, 5, 5, 2}) == block(5, 4, 5, 5), "turned about");
        check(fitting_cells({type, 5, 5, 0}, true) == Cells{{5, 5}}, "its model's floor is one cell");
    }
    check(takes({"analysis_bin", 5, 5, 0}) == block(5, 5, 7, 7), "the analysis bin is three by three from its corner");
    check(takes({"analysis_bin", 5, 5, 2}) == block(3, 3, 5, 5), "also turned");
    check(takes({"dispenser", 5, 5, 0}) == sorted({{5, 5}, {6, 5}, {5, 6}}), "the dispenser");

    RoomPlacement lab{"laboratory", 1, 1, Deck::kSub, 0};
    lab.along = lab.across = 5;
    lab.fittings = {{"lab_bench", 2, 2, 0}};
    check(!can_fit(lab, {"lab_bench", 2, 3, 0}), "nothing goes where the user stands");
    check(can_fit(lab, {"lab_bench", 2, 4, 0}), "behind that it does");
    check(!can_fit(lab, {"lab_bench", 3, 5, 0}), "nor may the user stand outside the room");

    // A cell of the brig hangs on the pointer by the (1, 1) of its two by three, every other piece by its own cell.
    const Cells around[4] = {block(9, 9, 10, 11), block(8, 9, 10, 10), block(9, 8, 10, 10), block(9, 9, 11, 10)};
    for (int q = 0; q < 4; ++q) {
        const Fitting held = held_fitting({"cell", 10, 10, q});
        check(takes(held) == around[q], "where a cell goes");
        check(fitting_pointer(held) == std::array<int, 2>{10, 10}, "and back to the pointer");
    }
    check(held_fitting({"bunk", 10, 10, 3}).x == 10 && held_fitting({"bunk", 10, 10, 3}).y == 10, "a bunk");
}

RE_TEST(world_reads_class_data_and_tuning) {
    const ClassData data = load_class_data(made_up_game(), 1);
    check(data.room("collector").running_cost_per_square == -100 && data.room("collector").cost_to_build == 50000,
          "collector");
    check(data.room("collector_node").running_cost_per_square == -5000, "a name of two words");
    check(data.classes.at("furn bunk").cost_to_buy_furniture == 500, "furniture");
    check(data.classes.at("disease cold").contagion == 5, "diseases");
    check(data.number("COLLECTOR_NODE_SPEND") == 40 && data.number("COLLECTOR_NODE_STORE") == 30,
          "the mission's file goes over that of missions/00");
}

RE_TEST(world_energy_runs_out) {
    const std::string dir = made_up_game();
    World world(dir, 1, two_rooms(0));
    // Both cost 36 cells x 100: more than the collector alone supplies, less than collector and node.
    world.add_room({"cargo_bay", 14, 1, Deck::kSub, 0}, {6, 6});
    world.add_room({"cargo_bay", 40, 1, Deck::kSub, 0}, {6, 6});
    const Room &near_bay = world.rooms()[2], &far_bay = world.rooms()[3], &node = world.rooms()[1];
    check(near_bay.priority > far_bay.priority, "the nearer room is served first");

    // Nothing stored: the node cannot take its energy at the first round and switches off.
    world.step();
    check(!node.switched_on && world.energy.supply == 4800, "only the collector supplies");
    check(world.energy.demand == 7200 && world.energy.available == 0, "not enough for both");
    steps(world, 14);
    check(far_bay.working() && node.working(), "power fades, it does not drop");
    world.step();
    check(!far_bay.working() && !node.working() && near_bay.working(), "after 16 rounds the far room is off");

    world.energy.stored = 10000;
    steps(world, 16);
    check(far_bay.working() && world.energy.stored == 10000, "stored energy powers too and is not used up");
    check(!node.switched_on, "the node stays off");

    World full(dir, 1, two_rooms(150000));
    full.step();
    check(full.energy.stored == 150000 - 40 - 40, "beyond 100000 the store drains, and the node takes its 40");
}

RE_TEST(world_rooms_take_their_cells) {
    World world(made_up_game(), 1, two_rooms(1000));
    check(world.room_at(Deck::kSub, 2, 13) && world.room_at(Deck::kSub, 9, 18) && !world.room_at(Deck::kSub, 10, 13) &&
              !world.room_at(Deck::kSub, 2, 19) && !world.room_at(Deck::kMid, 2, 13),
          "the collector turned east covers 8 by 6 cells");
    const auto refused = [&](const RoomPlacement& at) {
        try {
            world.add_room(at, {6, 6});
        } catch (const std::runtime_error&) {
            return true;
        }
        return false;
    };
    check(refused({"cargo_bay", 8, 14, Deck::kSub, 0}), "a room on a room");
    check(refused({"cargo_bay", 20, 27, Deck::kSub, 0}), "a room through the wall");
    check(refused({"gyro", 20, 1, Deck::kSub, 0}), "a room without class data");
    check(world.rooms().size() == 2 && !world.room_at(Deck::kSub, 12, 14), "a refused room leaves nothing behind");
    world.add_room({"cargo_bay", 252, 1, Deck::kSub, 0}, {6, 6});
    check(world.room_at(Deck::kSub, 1, 1) != nullptr, "the ring closes");
}

// The answers of the original in mission 1 (tools/oracle, space.txt), with its collector and node where they are here.
RE_TEST(world_room_fits_like_the_original) {
    const World world(made_up_game(), 1, two_rooms(1000));
    struct Case {
        const char* type;
        Deck deck;
        int x, y;
        bool fits;
    };
    constexpr Deck sub = Deck::kSub, mid = Deck::kMid;
    const Case cases[] = {
        // walls of the segment and ends of the deck
        {"vendor", sub, 6, 5, true},
        {"vendor", sub, 0, 8, false},
        {"vendor", sub, 1, 8, true},
        {"vendor", sub, 12, 8, true},
        {"vendor", sub, 13, 8, false},
        {"vendor", sub, 6, 0, false},
        {"vendor", sub, 6, 1, true},
        {"vendor", sub, 6, 28, true},
        {"vendor", sub, 6, 29, false},
        {"vendor", sub, 6, 30, false},
        // around the collector
        {"vendor", sub, 4, 8, true},
        {"vendor", sub, 4, 9, false},
        {"vendor", sub, 4, 20, false},
        {"vendor", sub, 4, 21, true},
        {"vendor", sub, 11, 9, false},
        // around the node and the lifts
        {"vendor", sub, 12, 18, false},
        {"vendor", sub, 12, 19, true},
        {"vendor", sub, 4, 1, false},
        {"vendor", sub, 5, 1, true},
        {"vendor", sub, 1, 3, false},
        {"vendor", sub, 1, 4, true},
        {"port", sub, 5, 5, true},
        {"port", sub, 11, 5, true},
        {"port", sub, 12, 5, false},
        {"port", mid, 5, 5, false},
        {"lavotron", sub, 13, 5, true},
        {"lavotron", sub, 14, 5, false},
        {"lavotron", sub, 5, 28, true},
        {"lavotron", sub, 5, 29, false},
        {"charger", sub, 14, 8, true},
        {"charger", sub, 15, 8, false},
        {"charger", sub, 10, 11, false},
        {"charger", sub, 11, 11, false},
        {"charger", sub, 11, 10, true},
    };
    for (const Case& c : cases)
        check(world.can_place({c.type, c.x, c.y, c.deck, 0}) == c.fits,
              std::string(c.type) + " at " + std::to_string(c.x) + "," + std::to_string(c.y));
    check(
        room_footprint({"lavotron", 0, 0, sub, 1}).along == 3 && room_footprint({"lavotron", 0, 0, sub, 1}).across == 2,
        "a quarter turn swaps the sides");
    check(!world.can_place({"gyro", 5, 5, sub, 0}), "an unknown room");
}

RE_TEST(world_crates_go_through_the_buffer) {
    MissionStart start = two_rooms(1000);
    start.locked_decks = {Deck::kMid};
    start.portables = {{"scutter_crate", "1", 6, 6, Deck::kSub, 0}, {"hard_plan_crate", "port", 12, 19, Deck::kSub, 0}};
    World world(made_up_game(), 1, start);
    check(!world.can_place({"vendor", 5, 5, Deck::kSub, 0}), "a crate is in the way");
    check(!world.can_place({"vendor", 5, 5, Deck::kMid, 0}), "a deck the mission keeps shut");
    check(!world.unpack(0, 5, 5, Deck::kSub, 0), "nothing in the buffer yet");

    check(world.beam_in(0) && world.beam_in(0) && world.portables.empty() && world.buffer.size() == 2, "beamed in");
    check(!world.put_down(0, Deck::kSub, 2, 13) && !world.put_down(0, Deck::kSub, 0, 0) &&
              !world.put_down(0, Deck::kSub, 16, 5),
          "not on a room, a lift or outside the segment");
    check(world.put_down(0, Deck::kSub, 6, 6) && world.buffer.size() == 1, "put down");
    check(!world.free_cell(Deck::kSub, 6, 6), "one crate a cell");

    check(!world.unpack(0, 4, 4, Deck::kSub, 0), "over the crate that was put down");
    check(world.unpack(0, 8, 4, Deck::kSub, 0), "the port");
    check(world.count("port") == 0 && world.buffer.empty() && world.energy.stored == 1000, "placed at no cost");
    add_scuzzer(world, 8, 20);
    check(rounds_until(world, [&] { return world.count("port") == 1; }) > 0, "built");

    for (int i = 0; i < kBufferSlots; ++i) world.buffer.push_back(world.portables.front());
    check(!world.beam_in(0), "the buffer holds ten");
}

// The numbers of the last line of each block are those read from the running original (tools/oracle, energy.txt).
RE_TEST_DATA(world_mission_1_energy) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    World world(dir, 1, start), again(dir, 1, start);
    check(start.energy == 75000 && world.energy.stored == 75000, "set energy");
    check(world.rooms().size() == 2 && world.portables.size() == 3, "rooms and crates");
    check(
        world.room_at(Deck::kSub, 2, 13) == &world.rooms()[0] && world.room_at(Deck::kSub, 13, 16) == &world.rooms()[1],
        "occupancy");

    steps(world, 2);
    check(world.energy.stored == 74975 && world.energy.supply == 24800 && world.energy.demand == 0 &&
              world.energy.available == 99775,
          "stored " + std::to_string(world.energy.stored) + ", available " + std::to_string(world.energy.available));
    steps(world, 208);
    check(world.energy.stored == 74975, "one helping every 30 of the node's seconds");
    steps(world, 1);
    check(world.energy.stored == 74950, "the second one after 210 rounds");
    check(world.rooms()[0].working() && world.rooms()[1].working(), "both work");

    steps(again, 211);
    check(same(world, again), "two runs give the same state");
}

RE_TEST(world_scuzzers_build_what_is_placed) {
    const std::string dir = made_up_game();
    MissionStart start = two_rooms(1000);
    start.portables = {{"hard_plan_crate", "port", 5, 3, Deck::kSub, 0}};
    World world(dir, 1, start);
    check(world.beam_in(0) && world.unpack(0, 8, 4, Deck::kSub, 0), "the port is placed");
    steps(world, 600);
    check(world.count("port") == 0 && world.scutter_count() == 0 && world.rooms()[2].work == 0,
          "without scuzzers it stays unbuilt");
    check(world.rooms()[2].at.stage == 0 && !world.rooms()[2].working(), "a building site, and it does nothing");
    check(world.energy.demand == 0, "a building site takes no energy");

    add_scuzzer(world, 1, 28);
    check(world.scutter_count() == 1, "scutter_count");
    const int revision = world.revision();
    int stages = 0, seen = 0;
    const int one = rounds_until(world, [&] {
        const int stage = world.rooms()[2].at.stage;
        if (stage != seen) seen = stage, ++stages;
        // It never walks through the other rooms.
        const Scuzzer& s = world.scuzzers()[0];
        check(!world.room_at(s.deck, s.x, s.y), "beside the rooms");
        return world.count("port") == 1;
    });
    // Sixteen cells of 255 at 60 a round are 68 rounds, after the walk.
    check(one > 68 && one < 130, "built after " + std::to_string(one) + " rounds");
    check(stages == 3 && world.revision() > revision, "in visible stages");
    steps(world, 1);
    check(world.energy.demand == 16, "and now it takes its energy");

    // Two are faster than one.
    World again(dir, 1, start);
    check(again.beam_in(0) && again.unpack(0, 8, 4, Deck::kSub, 0), "the port once more");
    add_scuzzer(again, 1, 28);
    add_scuzzer(again, 2, 28);
    const int two = rounds_until(again, [&] { return again.count("port") == 1; });
    check(two > 0 && two < one - 20, "two scuzzers: " + std::to_string(two));
}

RE_TEST(world_scuzzers_carry_crates) {
    MissionStart start = two_rooms(1000);
    start.portables = {{"scutter_crate", "1", 4, 4, Deck::kSub, 0}};
    World world(made_up_game(), 1, start);
    add_scuzzer(world, 8, 28);
    check(!world.carry(0, Deck::kSub, 2, 13) && !world.carry(1, Deck::kSub, 9, 9), "not onto a room, no crate 1");
    check(world.carry(0, Deck::kSub, 12, 9) && world.carry(0, Deck::kSub, 12, 6), "the newest order counts");
    check(rounds_until(world, [&] { return world.portables.empty(); }) > 0 && world.scuzzers()[0].load, "picked up");
    check(rounds_until(world, [&] { return !world.portables.empty(); }) > 0, "put down");
    check(world.portables[0].x == 12 && world.portables[0].y == 6 && !world.scuzzers()[0].load, "where it was to go");

    // A crate that is beamed away takes its order with it: the scuzzer goes on to other work.
    check(world.carry(0, Deck::kSub, 4, 4) && world.beam_in(0), "ordered and beamed away");
    world.drop_litter(Deck::kSub, 3, 3);
    check(rounds_until(world, [&] { return world.litter().empty(); }) > 0, "free for the next job");
}

RE_TEST(world_scuzzers_repair_wear) {
    MissionStart start = two_rooms(1000);
    World world(made_up_game(), 1, start);
    add_scuzzer(world, 8, 28);
    for (int i = 0; i < 7999; ++i) world.use(0);
    steps(world, 100);
    check(world.rooms()[0].wear == 15998, "below FIXIT nobody comes");
    world.use(0);
    const int rounds = rounds_until(world, [&] { return world.rooms()[0].wear == 0; });
    // 40 a round: 400 rounds, after the walk.
    check(rounds > 400 && rounds < 460, "repaired after " + std::to_string(rounds));
}

RE_TEST(world_worn_rooms_are_faulty_now_and_then) {
    World world(made_up_game(), 1, two_rooms(1000));
    const auto wear_to = [&](int wear) {
        while (world.rooms()[0].wear < wear) world.use(0);
    };
    wear_to(32766);
    check(rounds_until(world, [&] { return world.rooms()[0].faulty; }, 50000) < 0, "never below half the wear");

    wear_to(40000);
    int faults = 0, repaired = 0, held = 0, shortest = 1 << 30;
    for (int i = 0; i < 50000; ++i) {
        const bool before = world.rooms()[0].faulty;
        world.step(), ++held;
        const bool now = world.rooms()[0].faulty;
        if (before == now) continue;
        if (faults) shortest = std::min(shortest, held);
        ++(now ? faults : repaired), held = 0;
    }
    check(faults > 5 && repaired > 5, "above it comes and goes, " + std::to_string(faults) + " times");
    check(shortest > 600, "and stays for " + std::to_string(shortest) + " rounds or more");
    check(!world.rooms()[1].faulty, "the unworn one beside it works");

    check(rounds_until(world, [&] { return world.rooms()[0].faulty; }, 50000) >= 0, "faulty again");
    Bytes file;
    Archive out(file);
    world.archive(out);
    World loaded(made_up_game(), 1, two_rooms(1000));
    Reader reader(file);
    Archive in(reader);
    loaded.archive(in);
    check(loaded.rooms()[0].faulty, "saved");
    bool alike = true;
    for (int i = 0; i < 20000; ++i) {
        world.step(), loaded.step();
        alike = alike && world.rooms()[0].faulty == loaded.rooms()[0].faulty;
    }
    check(alike, "and the draws go on the same");

    check(rounds_until(world, [&] { return world.rooms()[0].faulty; }, 50000) >= 0, "faulty once more");
    wear_to(kWearMost);
    check(rounds_until(world, [&] { return !world.rooms()[0].faulty; }) >= 0 && !world.rooms()[0].working(),
          "a room that has stopped working is not faulty");
}

RE_TEST(world_scuzzers_clean_litter) {
    MissionStart start = two_rooms(1000);
    World world(made_up_game(), 1, start);
    world.drop_litter(Deck::kSub, 2, 13);
    check(world.litter().empty(), "none inside a room");
    world.drop_litter(Deck::kSub, 3, 3);
    world.drop_litter(Deck::kSub, 14, 27);
    steps(world, 100);
    check(world.litter().size() == 2, "it stays without scuzzers");
    add_scuzzer(world, 2, 4);
    check(rounds_until(world, [&] { return world.litter().size() == 1; }) > 0 && world.litter()[0].y == 27,
          "the nearer one first");
    check(rounds_until(world, [&] { return world.litter().empty(); }) > 0, "all clean");
}

// Junk and litter alike. A full scuzzer with more to fetch empties itself into the recycler (the exe, 0x440470).
RE_TEST(world_scuzzers_bring_rubbish_to_the_recycler) {
    MissionStart start = two_rooms(1000);
    start.rooms.push_back({"recycler", 5, 4, Deck::kSub, 0});
    for (int i = 0; i < 12; ++i) start.portables.push_back({"junk", "", 1 + i, 26, Deck::kSub, 0});
    World world(made_up_game(), 1, start);
    for (int i = 0; i < 12; ++i) world.drop_litter(Deck::kSub, 1 + i, 24);
    add_scuzzer(world, 14, 28);
    check(world.carry(11, Deck::kSub, 14, 20), "a piece can be ordered away, too");

    const Room& recycler = world.rooms()[2];
    const auto left = [&] { return world.cargo("junk") + world.litter().size(); };
    check(rounds_until(world, [&] { return recycler.units > 0; }) > 0, "a load arrives");
    check(recycler.units == 10 && recycler.value == 100 && left() == 14, "ten pieces of ten");
    check(rounds_until(world, [&] { return left() == 0; }) > 0, "all picked up");
    // The original never forgets what a scuzzer's earlier loads were worth: the second one brings 200.
    check(recycler.units == 20 && recycler.value == 300, "two loads: " + std::to_string(recycler.value));
    check(world.scuzzers()[0].junk == 4, "the rest stays with it until it is full");
    check(world.energy.stored <= 1000, "nobody works there: no energy");
}

RE_TEST(world_rubbish_without_a_recycler_is_lost) {
    MissionStart start = two_rooms(1000);
    for (int i = 0; i < 14; ++i) start.portables.push_back({"junk", "", 1 + i, 26, Deck::kSub, 0});
    World world(made_up_game(), 1, start);
    add_scuzzer(world, 14, 28);
    check(rounds_until(world, [&] { return world.portables.empty(); }) > 0, "cleared all the same");
    check(world.scuzzers()[0].junk == World::kMaxJunk && world.scuzzers()[0].junk_value == 100, "ten kept");
}

// Junk the player drops onto it waits there until a hired salt hog works: its skill + 1 pieces at a time.
RE_TEST(world_salt_hogs_work_at_the_recycler) {
    MissionStart start = two_rooms(5000);
    start.rooms.push_back({"recycler", 5, 4, Deck::kSub, 0});
    start.rooms.push_back({"port", 10, 24, Deck::kSub, 0});
    World world(made_up_game(), 1, start);
    for (int i = 0; i < 7; ++i) {
        world.buffer.push_back({"junk", "", 0, 0, Deck::kSub, 0});
        check(world.put_down(0, Deck::kSub, 6, 6), "onto the recycler");
    }
    const Room& recycler = world.rooms()[2];
    check(recycler.units == 7 && recycler.value == 70 && world.energy.stored == 5000, "it waits");
    world.add_peep({"salt_hog", false, {2, 0, 0}});
    steps(world, 200);
    check(recycler.units == 7, "a visitor does not work");

    check(world.hire(world.peeps()[0].number), "hired");
    std::vector<int> brought;
    bool waits = true, inside = true;
    for (int i = 0; i < 400; ++i) {
        const int units = recycler.units, pending = recycler.arm.pending;
        world.step();
        if (recycler.units < units) {
            brought.push_back(units - recycler.units);
            waits = waits && recycler.arm.pending == pending + 10 * brought.back();
        }
        const Peep& p = world.peeps()[0];
        if (p.job == Peep::Job::kUse && p.busy > world.walk_in(p)) {
            const std::array<float, 2> at = world.inside(p);
            inside = inside && at[0] > 5 && at[0] < 11 && at[1] > 4 && at[1] < 12 && !hidden(world, p);
        }
    }
    check(brought == std::vector<int>({3, 3, 1}) && waits, "three pieces at a time, ten each, for the arm");
    check(recycler.units == 0 && recycler.value == 0 && inside, "all used up, in sight at the machine");
    check(world.peeps()[0].job != Peep::Job::kUse, "then it goes");

    // At most four at once, each at a place of its own.
    for (int i = 0; i < 5; ++i) world.add_peep({"salt_hog", true, {0, 0, 0}});
    for (int i = 0; i < 90; ++i) {
        world.buffer.push_back({"junk", "", 0, 0, Deck::kSub, 0});
        world.put_down(0, Deck::kSub, 6, 6);
    }
    size_t most = 0;
    for (int i = 0; i < 200; ++i, world.step()) {
        std::set<int> places;
        for (const Peep& p : world.peeps())
            if (p.job == Peep::Job::kUse) check(places.insert(p.place).second, "a place of its own");
        most = std::max(most, places.size());
    }
    check(most == 4, "four work: " + std::to_string(most));
}

// Whatever is dropped onto it is gone, for as many units and as much energy as the exe says (0x46B480), even while it
// has no energy itself.
RE_TEST(world_the_recycler_takes_everything) {
    MissionStart start = two_rooms(5000);
    start.rooms.push_back({"recycler", 5, 4, Deck::kSub, 0});
    World world(made_up_game(), 1, start);
    const Room& recycler = world.rooms()[2];
    const auto fed = [&](const char* type, const char* content) {
        const int units = recycler.units, value = recycler.value;
        world.buffer.push_back({type, content, 0, 0, Deck::kSub, 0});
        check(world.put_down(world.buffer.size() - 1, Deck::kSub, 6, 6) && world.buffer.empty(), type);
        return std::array<int, 2>{recycler.units - units, recycler.value - value};
    };
    using Got = std::array<int, 2>;
    check(fed("junk", "") == Got{1, 10}, "junk");
    check(fed("industrial_crate", "") == Got{10, 750}, "goods for what the factory asks for them");
    check(fed("hard_plan_crate", "vendor") == Got{6, 1250}, "the plan of a room for its RecycleValue");
    check(fed("technology_crate", "@vendor") == Got{6, 1250}, "a technology like the plan of its room");
    check(fed("scutter_crate", "1") == Got{1, 250}, "a scuzzer");
    check(fed("furniture_crate", "bunk") == Got{0, 125}, "too little for a unit, as in the original");
    check(fed("bomb_crate", "") == Got{10, 0}, "what is worth nothing");
    check(world.portables.empty(), "nothing lies about");
}

World reloaded(const World& world, const std::string& dir, const MissionStart& start) {
    Bytes file;
    Archive out(file);
    World copy = world;
    copy.archive(out);
    World loaded(dir, 1, start);
    Reader reader(file);
    Archive in(reader);
    loaded.archive(in);
    return loaded;
}

// A scuzzer goes into the pattern buffer with what it has, and comes out of it with enough to reach a recharger.
RE_TEST(world_scuzzers_are_beamed) {
    MissionStart start = two_rooms(5000);
    start.rooms.push_back({"recycler", 5, 4, Deck::kSub, 0});
    start.portables = {{"ore_crate", "", 8, 22, Deck::kSub, 0}};
    const std::string dir = made_up_game();
    World world(dir, 1, start);
    add_scuzzer(world, 8, 20);
    // With a crate in its arms: that stays, and its order with it.
    check(world.carry(0, Deck::kSub, 13, 22), "to be carried");
    check(rounds_until(world, [&] { return world.scuzzers()[0].load && world.scuzzers()[0].x > 9; }) > 0, "on its way");
    const int battery = world.scuzzers()[0].battery, condition = world.scuzzers()[0].condition;
    check(!world.beam_scuzzer(1) && world.beam_scuzzer(0), "beamed up");
    check(world.scuzzers().empty() && world.scutter_count() == 1 && world.energy.stored <= 5000, "in the buffer");
    check(world.portables.size() == 1 && world.portables[0].x > 8, "it leaves the crate where it was");
    const PortablePlacement held = world.buffer.at(0);
    check(held.battery == battery && held.condition == condition, "it keeps its battery");
    steps(world, 60);
    world = reloaded(world, dir, start);
    check(world.buffer.at(0).battery == battery, "no less for lying there, and saved");

    check(!world.put_down(0, Deck::kSub, 3, 14) && !world.put_down(0, Deck::kSub, 30, 14), "not onto a room");
    check(world.put_down(0, Deck::kSub, 10, 24) && world.buffer.empty(), "put down");
    const Scuzzer& s = world.scuzzers().at(0);
    check(s.x == 10 && s.y == 24 && s.battery == battery && !s.load && !s.police, "as it was");
    check(rounds_until(world, [&] { return !s.load && world.portables.size() == 1 && world.portables[0].x == 13; }) > 0,
          "it brings the crate to where it was to go");

    // An empty one gets a little (the exe, 0x4D6B90).
    check(world.beam_scuzzer(0), "again");
    world.buffer[0].battery = 0, world.buffer[0].value = 300;
    check(world.put_down(0, Deck::kSub, 10, 24) && world.scuzzers()[0].battery == 50, "50 of 10000");
    check(world.scuzzers()[0].junk_value == 300, "what it has gathered");

    check(world.beam_scuzzer(0) && world.put_down(0, Deck::kSub, 6, 6), "onto the recycler");
    check(world.scuzzers().empty() && world.buffer.empty() && world.scutter_count() == 0, "it is gone");
    check(world.rooms()[2].units == 20 && world.rooms()[2].value == 250, "20 units, its RecycleValue");

    add_scuzzer(world, 8, 20);
    world.buffer.assign(kBufferSlots, {"junk", "", 0, 0, Deck::kSub, 0});
    check(!world.beam_scuzzer(0) && world.scuzzers().size() == 1, "no free slot");
}

// The living stay where they are, the dead lie about until they burst or somebody takes them away.
RE_TEST_DATA(world_bodies_are_beamed) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    start.rooms.push_back({"recycler", 5, 4, Deck::kSub, 0});
    World world(dir, 1, start);
    const size_t recycler = world.rooms().size() - 1;
    int units = 0, value = 0;
    for (const char* race : kRaces) {
        world.add_peep({race, true});
        const int number = world.peeps()[0].number;
        steps(world, 1);
        check(world.portables.empty() && !world.beam_in(0), "nothing to beam up of the living");
        world.peep(number)->needs[kBody] = 0;
        while (world.peep(number)) steps(world, 1);
        check(world.portables.size() == 1 && world.portables[0].type == kDeadBody && world.portables[0].content == race,
              std::string("a body: ") + race);
        check(!world.beam_in(0), "not before it has fallen");
        steps(world, kDyingRounds);
        check(world.beam_in(0) && world.portables.empty(), "beamed up");
        world = reloaded(world, dir, start);
        // Down and up again.
        check(world.put_down(0, Deck::kSub, 3, 24) && world.portables.at(0).x == 3 && world.beam_in(0), "put down");
        check(world.put_down(0, Deck::kSub, 6, 6) && world.buffer.empty(), "onto the recycler");
        const Room& room = world.rooms()[recycler];
        const int worth = world.recycle_value(kDeadBody, race);
        check(room.units == units + 20 && room.value == value + worth && worth >= 100, race + std::to_string(worth));
        units = room.units, value = room.value;
    }
    check(world.recycle_value(kDeadBody, "salt_hog") == 100 && world.recycle_value(kDeadBody, "gor") == 200 &&
              world.recycle_value(kDeadBody, "turakken") == 150 && world.recycle_value(kDeadBody, "gem_slug") == 1000,
          "their RecycleValue");
    check(world.recycle_value(kBeamedScuzzer, "1") == 250 && world.recycle_value(kBeamedScuzzer, kPoliceScutter) == 500,
          "of the scuzzers");

    // Left alone it bursts within 2048 rounds, and blocks nobody's way.
    world.add_peep({"salt_hog", true});
    const int number = world.peeps()[0].number;
    world.peep(number)->needs[kBody] = 0;
    while (world.peep(number)) steps(world, 1);
    const int lay = rounds_until(world, [&] { return world.portables.empty(); }, 2100);
    check(lay >= kDyingRounds && lay <= 2048 + kDyingRounds && world.bursts().size() == 1, std::to_string(lay));
}

// Mission 3 brings one visitor in ten ill (DISEASE_DOCKING_CHANCE), mission 1 none; who the script places never is.
RE_TEST_DATA(world_visitors_arrive_ill) {
    const std::string dir = game_dir + "/app";
    const auto ill = [&](int mission) {
        World world(dir, mission, two_rooms(100000));
        world.add_room({"port", 8, 2, Deck::kSub, 0}, {4, 4});
        for (int i = 0; i < 20; ++i) world.add_peep({"grey"});
        for (const Peep& p : world.peeps()) check(!p.disease, "a guest of the script is healthy");
        world.set_arrivals("salt_hog", 1, 200);
        int last = world.peeps().back().number, came = 0, sick = 0;
        for (int round = 0; round < 150 * World::kRoundsPerSecond; ++round) {
            steps(world, 1);
            for (const Peep& p : world.peeps())
                if (p.number > last) last = p.number, ++came, sick += p.disease != 0;
        }
        check(came > 100, "they come: " + std::to_string(came));
        return sick;
    };
    const int three = ill(3);
    check(three > 0 && three < 50, "ill in mission 3: " + std::to_string(three));
    check(ill(1) == 0, "nobody in mission 1");
}

// A wrapper goes into a bin in sight instead of onto the floor, and a scuzzer empties the bin once more than three
// are in it.
RE_TEST_DATA(world_litter_bins) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    world.buffer.assign(1, {"furniture_plan_crate", "litter_bin", 0, 0, Deck::kSub, 0});
    check(world.unpack(0, 6, 6, Deck::kSub, 0) && world.rooms().back().at.type == "litter_bin",
          "out of the crate it stands at once");
    const size_t bin = world.rooms().size() - 1;
    steps(world, 700);
    Guest guest{"salt_hog", true};
    guest.needs.fill(9900);
    guest.at = {{7, 6}};
    world.add_peep(guest);
    const int number = world.peeps().back().number;
    for (int i = 1; i <= 4; ++i) {
        const size_t lying = world.litter().size();
        world.peep(number)->wrapper = true, world.peep(number)->drops_after = world.round() + 3000;
        // It would stroll off, so it is put back next to the bin until it has seen it.
        const auto binned = [&] {
            Peep& p = *world.peep(number);
            if (p.wrapper && p.detour < 0) p.x = p.from_x = 7, p.y = p.from_y = 6;
            return !p.wrapper;
        };
        check(rounds_until(world, binned) >= 0 && world.rooms()[bin].units == i && world.litter().size() == lying,
              "into the bin: " + std::to_string(i) + " " + std::to_string(world.rooms()[bin].units));
    }
    const size_t droids = world.scuzzers().size();
    add_scuzzer(world, 3, 6);
    check(rounds_until(world, [&] { return !world.rooms()[bin].units; }) >= 0, "a scuzzer empties it");
    int junk = 0;
    for (size_t i = 0; i < world.scuzzers().size(); ++i) junk += world.scuzzers()[i].junk;
    check(junk == 4, "with four in its arms: " + std::to_string(junk) + " " + std::to_string(droids));
}

RE_TEST_DATA(world_scuzzers_sweep_the_dead) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    add_scuzzer(world, 8, 20);
    Guest guest{"salt_hog", true};
    guest.at = {{9, 20}};
    world.add_peep(guest);
    const int number = world.peeps()[0].number;
    world.peep(number)->needs[kBody] = 0;
    while (world.peep(number)) steps(world, 1);
    check(world.portables.size() == 1 && world.portables[0].type == kDeadBody, "a body");
    check(rounds_until(world, [&] { return world.portables.empty(); }) >= 0 && world.bursts().empty(),
          "swept away, not burst");
    int junk = 0, value = 0;
    for (const Scuzzer& s : world.scuzzers()) junk += s.junk, value += s.junk_value;
    check(junk == 1 && value == world.recycle_value(kDeadBody, "salt_hog"), "one piece of its worth");
}

// A piece comes out of a room as long as nobody uses it, and goes into any room where it belongs and fits.
RE_TEST_DATA(world_furniture_is_beamed) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    start.rooms.push_back({"recycler", 5, 24, Deck::kSub, 0});
    World world(dir, 1, start);
    const size_t recycler = world.rooms().size() - 1, bay = recycler + 1;
    const RoomPlacement plan{
        "sick_bay", 4, 3, Deck::kSub,
        0,          5, 5, {{"door", 6, 7, 2}, {"clock", 4, 5, 3}, {"lavalamp", 8, 7, 0}, {"health_charts", 6, 4, 0}}};
    world.add_room(plan, room_footprint(plan));
    const std::vector<Fitting>& pieces = world.rooms()[bay].at.fittings;
    const int energy = world.energy.stored;
    check(!world.beam_piece(bay, 0) && !world.beam_piece(recycler, 0) && !world.beam_piece(bay, 4), "no doors");

    // While the sick are treated at the charts these stay; what stood before them goes.
    world.add_peep({"grey", true, {3, 0, 0}});
    Guest guest{"zedem_monk", false};
    guest.needs[kBody] = 6000, guest.disease = 3;
    world.add_peep(guest);
    using State = Medidroid::State;
    const auto treats = [&] {
        const std::vector<Medidroid>& droids = world.rooms()[bay].medidroids;
        return !droids.empty() && droids.back().state == State::kTreats;
    };
    check(rounds_until(world, treats, 3000) > 0 && !world.beam_piece(bay, 3), "in use");
    check(world.beam_piece(bay, 1) && pieces.size() == 3 && pieces[1].type == "lavalamp", "the clock");
    check(treats(), "the treatment goes on");
    check(rounds_until(world, [&] { return world.cured() == 1; }, 3000) > 0, "to its end");
    check(world.buffer.at(0).content == "clock" && world.energy.stored >= energy - 50, "beaming is free");
    world = reloaded(world, dir, start);

    const std::vector<Fitting>& after = world.rooms()[bay].at.fittings;
    check(!world.put_down(0, Deck::kSub, 6, 5) && !world.put_down(0, Deck::kSub, 12, 20), "it hangs on walls only");
    check(world.put_down(0, Deck::kSub, 8, 5) && after.back().type == "clock" && after.back().quarter_turns == 1,
          "on the wall across, and turned to it");
    check(world.rooms()[bay].medidroids.size() == after.size(), "the droids keep their places");
    check(world.beam_piece(bay, 1) && !world.put_down(0, Deck::kSub, 6, 4), "the lamp does not fit onto the charts");
    check(world.put_down(0, Deck::kSub, 4, 7, 2) && after.back().quarter_turns == 2, "as the player turns it");

    for (const char* type : {"clock", "lavalamp"}) {
        const auto at = std::find_if(after.begin(), after.end(), [&](const Fitting& f) { return f.type == type; });
        const int units = world.rooms()[recycler].units, value = world.rooms()[recycler].value;
        check(world.beam_piece(bay, static_cast<size_t>(at - after.begin())), type);
        check(world.put_down(0, Deck::kSub, 6, 25) && world.buffer.empty(), "onto the recycler");
        const int worth = world.rooms()[recycler].value - value;
        check(world.rooms()[recycler].units == units + 20 && worth == (type == std::string("clock") ? 50 : 75),
              std::string(type) + " " + std::to_string(worth));
    }
    check(world.recycle_value(kBeamedPiece, "bunk") == 125 && world.recycle_value(kBeamedPiece, "x_ray_machine") == 750,
          "their RecycleValue");
}

// Saves from before the bench took three cells hold its two: they load as they were, side by side too.
RE_TEST_DATA(world_benches_of_two_cells_still_load) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    for (const int x : {5, 7}) world.add_room({"plaza_bench", x, 21, Deck::kSub, 0}, {2, 1});
    world = reloaded(world, dir, start);
    const Room* const left = world.room_at(Deck::kSub, 6, 21);
    const Room* const right = world.room_at(Deck::kSub, 7, 21);
    check(left && right && left != right && left->size.along == 2 && right->size.along == 2, "both stand");
    check(world.beam_free(world.rooms().size() - 1) && !world.room_at(Deck::kSub, 8, 21), "and can be beamed up");
}

// A bench, a lamp or a litter bin stands on free floor anywhere, is beamed up from there while nobody is on its way to
// it, and comes down on any free cells again (the exe, 0x473140, 0x413900 and 0x414CC0).
RE_TEST_DATA(world_free_furniture_is_beamed) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    // Where the player may build a bench, found: from that column on.
    const auto spot = [&](int from) {
        for (int x = from; x < kRingCells / 2; ++x)
            for (int y = 3; y < 26; ++y)
                if (world.can_place({"plaza_bench", x, y, Deck::kSub, 0})) return std::array<int, 2>{x, y};
        return std::array<int, 2>{-1, -1};
    };
    const auto [x, y] = spot(-kRingCells / 2);
    check(x >= 0, "free floor");
    const size_t rooms = world.rooms().size();
    world.buffer.assign(1, {"furniture_plan_crate", "plaza_bench", 0, 0, Deck::kSub, 0});
    check(world.unpack(0, x, y, Deck::kSub, 0) && world.rooms().size() == rooms + 1, "a bench of its crate");
    check(world.room_at(Deck::kSub, x + 2, y) && !world.can_stand({"plaza_lamp", x + 2, y, Deck::kSub, 0}) &&
              !world.room_at(Deck::kSub, x + 3, y),
          "it takes three");

    // Up it goes: its cells are free, the others are as they were.
    const std::string last = world.rooms()[rooms - 1].at.type;
    const int before = world.revision();
    check(world.beam_free(rooms) && world.rooms().size() == rooms && world.revision() != before, "beamed up");
    check(world.buffer.size() == 1 && world.buffer.back().type == kBeamedPiece &&
              world.buffer.back().content == "plaza_bench" && !world.room_at(Deck::kSub, x, y),
          "a piece of furniture in the buffer");
    check(world.rooms().back().at.type == last && !world.beam_free(0),
          "what stood before is untouched, and is no bench");

    // Saved in between, then the corridor again, turned.
    world = reloaded(world, dir, start);
    check(world.buffer.size() == 1 && world.buffer[0].content == "plaza_bench", "it is still in the buffer");
    const RoomPlacement taken = world.rooms().front().at;
    check(!world.put_down(0, Deck::kSub, taken.x, taken.y, 0), "not onto a room");
    check(!world.put_down(0, Deck::kSub, world.span(Deck::kSub).end_cell(), y, 0) &&
              !world.put_down(0, Deck::kSub, x, kSegmentCellsAcross, 0),
          "not off the deck");
    check(world.put_down(0, Deck::kSub, x, y, 1) && world.buffer.empty() && world.rooms().size() == rooms + 1,
          "set down");
    const Room& stands = world.rooms().back();
    check(stands.at.type == "plaza_bench" && stands.at.quarter_turns == 1 && world.room_at(Deck::kSub, x, y + 2) &&
              !world.room_at(Deck::kSub, x + 1, y),
          "turned, so it takes three cells down");
    // Saved while it stands, it can still be beamed up.
    world = reloaded(world, dir, start);
    check(world.rooms().size() == rooms + 1 && world.room_at(Deck::kSub, x, y + 1) &&
              world.room_at(Deck::kSub, x, y + 1)->at.type == "plaza_bench",
          "it stands after loading");
    check(world.beam_free(rooms) && world.rooms().size() == rooms && world.put_down(0, Deck::kSub, x, y, 1) &&
              world.rooms().size() == rooms + 1,
          "up and down again");
    world.buffer.assign(kBufferSlots, {"junk", "", 0, 0, Deck::kSub, 0});
    check(!world.beam_free(rooms) && world.rooms().size() == rooms + 1, "the buffer is full");
    world.buffer.clear();

    // Somebody on the way to the next room, which moves up.
    world.buffer.assign(1, {"furniture_plan_crate", "litter_bin", 0, 0, Deck::kSub, 0});
    const auto [bx, by] = spot(x + 4);
    check(bx >= 0 && world.unpack(0, bx, by, Deck::kSub, 0), "a bin after it");
    check(world.beam_free(rooms) && world.room_at(Deck::kSub, bx, by) == &world.rooms()[rooms] &&
              world.room_at(Deck::kSub, bx, by)->at.type == "litter_bin",
          "the room behind it moves up");
    world.add_peep({"salt_hog", true});
    Peep& peep = *world.peep(world.peeps().back().number);
    peep.job = Peep::Job::kGo, peep.target = static_cast<int>(rooms);
    check(!world.beam_free(rooms), "not with somebody on the way to it");
}

// The energy waits until the arm has turned to the collector (the exe, 0x46A8E0).
RE_TEST(world_the_recyclers_arm_brings_the_energy) {
    MissionStart start = two_rooms(5000);
    start.rooms[1].type = "port";  // no node, which would take energy
    start.rooms[1].x = 9, start.rooms[1].y = 24;
    start.rooms.push_back({"recycler", 5, 2, Deck::kSub, 0});
    World world(made_up_game(), 1, start);
    for (int i = 0; i < 6; ++i) {
        world.buffer.push_back({"junk", "", 0, 0, Deck::kSub, 0});
        world.put_down(0, Deck::kSub, 6, 6);
    }
    world.add_peep({"salt_hog", true, {5, 0, 0}});
    const Room &collector = world.rooms()[0], &recycler = world.rooms()[2];
    const Arm& arm = recycler.arm;
    check(rounds_until(world, [&] { return arm.pending == 60; }) > 0 && world.energy.stored == 5000, "it waits");
    const auto doors = [&] {
        return std::count_if(arm.doors.begin(), arm.doors.end(), [](const Arm::Door& d) { return d.moving; });
    };
    check(doors() == 1 && arm.state == Arm::State::kRest, "the door of its place");
    // Open at two a round the first time, shut at one.
    const int door = rounds_until(world, [&] { return arm.state == Arm::State::kAim; });
    check(door >= 90 && door <= 100 && doors() == 0, "the door: " + std::to_string(door));
    // Saved while it turns, it goes on alike.
    steps(world, 5);
    Bytes file;
    Archive out(file);
    world.archive(out);
    World loaded(made_up_game(), 1, start);
    Reader reader(file);
    Archive in(reader);
    loaded.archive(in);
    int glow = 0;
    const int turned = rounds_until(world, [&] {
        glow = std::max(glow, arm.glow);
        return world.energy.stored > 5000;
    });
    check(turned > 7 && turned < 60 && glow > 128, "the arm: " + std::to_string(turned));
    check(world.energy.stored == 5060 && arm.pending == 0 && arm.fired == world.round(), "all in one shot");
    steps(loaded, turned);
    check(loaded.energy.stored == 5060 && loaded.rooms()[2].arm.fired == arm.fired &&
              loaded.rooms()[2].arm.angles == arm.angles,
          "the saved one in the same round");
    const std::array<int, 3> aim = arm_aim(recycler, collector);
    for (size_t i = 0; i < aim.size(); ++i) check(std::abs(arm.angles[i] - aim[i]) < 128, "at the collector");
    check(rounds_until(world, [&] { return arm.state == Arm::State::kRest && arm.angles[1] < 129; }) > 0, "and back");
    steps(world, 200);
    check(world.energy.stored == 5060 && arm.state == Arm::State::kRest, "once");

    // Straight along the ring to a collector to the east, and the short way round to one behind segment 0.
    Room from = recycler, to = collector;
    to.at.x = from.at.x + 10, to.size = from.size, to.at.y = from.at.y;
    check(arm_aim(from, to)[0] == 512 * 256, "east");
    to.at.x = kRingCells - 10;
    check(arm_aim(from, to)[0] == 1536 * 256, "west");
}

// A criminal salt hog works for itself, now and then: half of what it recycles comes out of the store (0x43C8D0).
RE_TEST(world_criminal_salt_hogs_steal_at_the_recycler) {
    MissionStart start = two_rooms(5000);
    start.rooms[1].type = "port";
    start.rooms[1].x = 9, start.rooms[1].y = 24;
    start.rooms.push_back({"recycler", 5, 2, Deck::kSub, 0});
    World world(made_up_game(), 1, start);
    for (int i = 0; i < 90; ++i) {
        world.buffer.push_back({"junk", "", 0, 0, Deck::kSub, 0});
        world.put_down(0, Deck::kSub, 6, 6);
    }
    Guest thief{"salt_hog", false, {5, 0, 0}};
    thief.criminal = true;
    world.add_peep(thief);
    const int number = world.peeps()[0].number, money = world.peeps()[0].money;
    check(world.peeps()[0].crime > 0 && world.peeps()[0].crime < 128, "a criminal");
    world.peep(number)->crime = 600;  // always tempted
    const Room& recycler = world.rooms()[2];
    check(rounds_until(world, [&] { return recycler.units < 90; }) > 0, "without being hired");
    check(recycler.units == 84 && world.peep(number)->money == money + 30, "thirty for itself");
    check(world.energy.stored == 4970 && recycler.arm.pending == 30, "out of the store, the rest is shot");
    check(!world.price_tags().empty() && world.price_tags().back().amount == -30, "the number over it");
    // An honest one, or a criminal that is not at it, brings all.
    world.peep(number)->crime = 0;
    world.peep(number)->thieving = false;
    world.hire(number);
    const int units = recycler.units, pending = recycler.arm.pending, stored = world.energy.stored;
    check(rounds_until(world, [&] { return recycler.units < units; }) > 0, "hired it goes on");
    check(recycler.arm.pending == pending + 60 && world.energy.stored == stored, "all of it");
}

// The exe, 0x433300 and 0x426810: of two lavotrons the usual price gets the nearer one. At twice that its score is
// 0.7, worth a walk of up to 35 squares at 0.99 a square, and free it is 1.4. Paying changes the mood.
RE_TEST(world_a_visitor_weighs_the_price_of_a_place) {
    const std::string dir = made_up_game();
    std::ofstream(dir + "/missions/00/moods in00.txt", std::ios::binary | std::ios::app)
        << "MOOD_COSTS_DOUBLE: dear\r\n-2000 0 0 0 0 0 0 0 0 (Salt hog)\r\n"
           "MOOD_COSTS_ZERO: free\r\n500 0 0 0 0 0 0 0 0 (Salt hog)\r\n";
    // Scores above the fifteen bits of the draw, so that the best one always wins; and a place in sight is worth
    // nothing.
    std::ofstream(dir + "/missions/00/build changers in00.txt", std::ios::binary | std::ios::app)
        << "ROOM_SCORE_BUILT   300\r\nROOM_SCORE_HAS_SPACE   1\r\n";

    struct Visit {
        bool nearer;
        int paid, mind;
    };
    // nearer and farther: -1 free, 0 as usual, 1 double.
    const auto visit = [&](int nearer, int farther, bool hired) {
        MissionStart start = two_rooms(5000);
        start.rooms.push_back({"port", 10, 24, Deck::kSub, 0});
        // From the port one is nine squares away as the crow flies and the other seventeen.
        start.rooms.push_back({"lavotron", 2, 27, Deck::kSub, 0});
        start.rooms.push_back({"lavotron", 10, 6, Deck::kSub, 0});
        World world(dir, 1, start);
        for (const auto& [room, arrow] : {std::pair{3, nearer}, {4, farther}})
            while (arrow && world.step_price(static_cast<size_t>(room), arrow)) {
            }
        world.add_peep({"salt_hog", false, {0, 0, 0}});
        const int number = world.peeps()[0].number;
        if (hired) world.hire(number);
        const int money = world.peep(number)->money;
        check(rounds_until(world, [&] { return world.peep(number)->job == Peep::Job::kUse; }) >= 0, "it gets there");
        const Peep& p = *world.peep(number);
        return Visit{p.target == 3, money - p.money, p.needs[kMind]};
    };

    const Visit usual = visit(0, 0, false);
    check(usual.nearer && usual.paid > 0, "the nearer of two alike");
    const Visit dear = visit(1, 0, false);
    check(!dear.nearer && dear.mind == usual.mind, "the nearer is dear: the walk to the other is worth it");
    const Visit both = visit(1, 1, false);
    check(both.nearer && both.mind == usual.mind - 2000 && both.paid > usual.paid, "both dear: the nearer, unhappily");
    const Visit free = visit(0, -1, false);
    check(!free.nearer && free.paid == 0 && free.mind == usual.mind + 500, "a free one is worth the walk");
    const Visit resident = visit(1, 0, true);
    check(resident.nearer && resident.paid == 0, "a resident pays nothing and does not look at the price");
    // With a way that counts for more, the same walk is no longer worth it.
    std::ofstream(dir + "/missions/00/build changers in00.txt", std::ios::binary | std::ios::app)
        << "ROOM_SCORE_SCALE_PER_SQUARE   0.9\r\n";
    check(visit(1, 0, false).nearer, "too far: the dear one all the same");
}

// Ten seconds unless a file names SCUZZER_LEAVE_CRATES_ALONE_TIME (0x4D6B90, 0x43F2F0).
RE_TEST(world_scuzzers_leave_alone_what_was_just_put_down) {
    World world(made_up_game(), 1, two_rooms(1000));
    add_scuzzer(world, 8, 20);
    world.buffer.push_back({"junk", "", 0, 0, Deck::kSub, 0});
    check(world.put_down(0, Deck::kSub, 9, 20), "put down beside it");
    steps(world, 59);
    check(world.scuzzers()[0].job == Scuzzer::Job::kIdle && world.portables.size() == 1, "left alone");
    const int after = rounds_until(world, [&] { return world.portables.empty(); });
    check(after > 0 && after < 30, "then cleared away: " + std::to_string(after));
    world.add_portable({"junk", "", 9, 20, Deck::kSub, 0});
    steps(world, 2);
    check(world.scuzzers()[0].job == Scuzzer::Job::kClean, "what the player did not put there at once");
}

// The segment behind the bulkhead: walked to between the leaves once they are far enough apart, and built in.
RE_TEST(world_second_segment_is_used) {
    World world(made_up_game(), 1, two_rooms(1000));
    add_scuzzer(world, 8, 20);
    const RoomPlacement charger{"charger", 24, 10, Deck::kSub, 0};
    check(world.span(Deck::kSub).end_cell() == kSegmentCellsAlong && !world.can_place(charger) &&
              !world.free_cell(Deck::kSub, 24, 10),
          "shut");
    check(!world.open_segment(Deck::kSub, 1), "not offered");
    world.offer_segment(1);
    world.energy.stored = 99;
    check(!world.open_segment(Deck::kSub, 1) && world.segments() == 1 && world.energy.stored == 99,
          "one short of the price");
    world.energy.stored = 1000;
    check(world.open_segment(Deck::kSub, 1) && world.segments() == 2 && world.span(Deck::kSub).opened == 0, "opened");
    check(world.energy.stored == 900, "and paid");
    check(world.can_place(charger) && world.free_cell(Deck::kSub, 24, 10), "the player's");
    world.buffer.push_back({"hard_plan_crate", "charger", 0, 0, Deck::kSub, 0});
    check(world.unpack(0, 24, 10, Deck::kSub, 0), "a site behind it");
    steps(world, 15);
    check(world.scuzzers()[0].x == 8, "no way through yet");
    int crossed = -1;
    check(rounds_until(world,
                       [&] {
                           const Scuzzer& s = world.scuzzers()[0];
                           if (crossed < 0 && s.x == kSegmentCellsAlong) crossed = s.y;
                           return world.count("charger") == 1;
                       }) > 0,
          "built");
    check(crossed >= 3 && crossed < 29, "between the leaves");
    check(rounds_until(
              world, [&] { return world.span(Deck::kSub).opened == kBulkheadOpen; }, 221) >= 0,
          "open after 221 rounds");
}

// Only the player's segments are walked in: junk in the segment before the first one, which the player does not own,
// stays out of reach. Its cells count down from -1, where a plain division would put the first fifteen in segment 0.
RE_TEST(world_scuzzers_stay_out_of_the_segment_before_the_first) {
    World world(made_up_game(), 1, two_rooms(1000));
    add_scuzzer(world, 8, 20);
    world.add_portable({"junk", "", -3, 20, Deck::kSub, 0});
    int lowest = world.scuzzers()[0].x;
    for (int round = 0; round < 300; ++round, world.step()) lowest = std::min(lowest, world.scuzzers()[0].x);
    check(lowest >= 0, "the scuzzer stays in the first segment, lowest cell " + std::to_string(lowest));
    check(std::any_of(world.portables.begin(), world.portables.end(),
                      [](const PortablePlacement& p) { return p.type == "junk" && p.x == -3; }),
          "the junk lies where it is");
}

// Crates and junk on the floor block the way: a scuzzer walled in by them does not get to the junk outside. The junk
// of the wall was just put down, so it is no job of its own.
RE_TEST(world_scuzzers_do_not_walk_through_crates_and_junk) {
    World world(made_up_game(), 1, two_rooms(1000));
    add_scuzzer(world, 8, 20);
    const int alone = 1000000;
    world.add_portable({"hard_plan_crate", "vendor", 7, 20, Deck::kSub, 0});
    world.add_portable({"ore_crate", "", 8, 19, Deck::kSub, 0});
    world.add_portable({"junk", "", 9, 20, Deck::kSub, 0, -1000, alone});
    world.add_portable({"junk", "", 8, 21, Deck::kSub, 0, -1000, alone});
    world.add_portable({"junk", "", 8, 25, Deck::kSub, 0});
    steps(world, 300);
    const Scuzzer& s = world.scuzzers()[0];
    check(s.x == 8 && s.y == 20, "the scuzzer stays inside, at " + std::to_string(s.x) + "," + std::to_string(s.y));
    check(world.portables.size() == 5, "the junk outside lies where it is");
}

// The segment before the first one: its cells count down from -1, and the scripts' number for it goes the other way
// round the ring.
RE_TEST(world_segment_before_the_first_is_used) {
    World world(made_up_game(), 1, two_rooms(1000));
    add_scuzzer(world, 8, 20);
    check(world.segment_numbered(15) == -1 && world.segment_numbered(1) == 1, "the short way round");
    check(segment_of(-1) == -1 && segment_of(-16) == -1 && segment_of(-17) == -2 && within_segment(-1) == 15, "cells");
    world.offer_segment(-1);
    check(
        !world.open_segment(Deck::kSub, 1) && !world.open_segment(Deck::kSub, -2) && world.open_segment(Deck::kSub, -1),
        "only the one offered");
    check(world.span(Deck::kSub).first == -1 && world.segments() == 2 && world.first_segment() == 0,
          "one before the first");
    world.offer_segment(1);
    check(world.open_segment(Deck::kSub, 1) && world.segments() == 3, "and the one behind it");
    world.offer_segment(0);
    check(!world.can_open(Deck::kSub, 0), "nothing to offer that is the player's");
    world.buffer.push_back({"hard_plan_crate", "charger", 0, 0, Deck::kSub, 0});
    check(world.unpack(0, -8, 10, Deck::kSub, 0) && world.room_at(Deck::kSub, -8, 10), "a site in it");
    check(rounds_until(world, [&] { return world.count("charger") == 1; }) > 0, "a scuzzer goes there and builds");
    world.add_portable({"junk", "", -3, 20, Deck::kSub, 0});

    Bytes file;
    Archive out(file);
    world.archive(out);
    World loaded(made_up_game(), 1, two_rooms(1000));
    Reader reader(file);
    Archive in(reader);
    loaded.archive(in);
    check(
        loaded.span(Deck::kSub).first == -1 && loaded.span(Deck::kSub).count == 3 && loaded.room_at(Deck::kSub, -8, 10),
        "saved");
    steps(world, 500), steps(loaded, 500);
    check(same(world, loaded), "and goes on the same");
}

// A bulkhead is bought for its deck alone: the other two decks of the segment stay shut until theirs are.
RE_TEST(world_bulkheads_are_bought_deck_by_deck) {
    World world(made_up_game(), 1, two_rooms(1000));
    world.offer_segment(1);
    check(world.segment_decks() == 3, "three decks of the first segment");
    check(world.open_segment(Deck::kSub, 1) && world.energy.stored == 900, "the sub deck");
    check(world.free_cell(Deck::kSub, 24, 10) && !world.free_cell(Deck::kMid, 24, 10) &&
              !world.free_cell(Deck::kBio, 24, 10),
          "the other two stay shut");
    check(world.span(Deck::kMid).count == 1 && world.span(Deck::kBio).count == 1 && world.segment_decks() == 4 &&
              world.segments() == 2,
          "one deck more");
    check(!world.can_open(Deck::kSub, 1) && world.can_open(Deck::kMid, 1), "the next to be had is another");
    world.lock(Deck::kBio, true);
    check(world.segment_decks() == 4, "a deck the script shuts still counts, as in the original");

    Bytes file;
    Archive out(file);
    world.archive(out);
    World loaded(made_up_game(), 1, two_rooms(1000));
    Reader reader(file);
    Archive in(reader);
    loaded.archive(in);
    check(loaded.span(Deck::kSub).count == 2 && loaded.span(Deck::kMid).count == 1, "saved deck by deck");
    check(loaded.open_segment(Deck::kMid, 1) && loaded.segment_decks() == 5 && loaded.energy.stored == 800,
          "and bought deck by deck");
}

// With SEGMENT_MUST_OWN_ALL nothing leads on from a segment while another of its decks is missing.
RE_TEST(world_the_tuning_can_ask_for_all_decks_first) {
    const std::string dir = made_up_game();
    std::ofstream(dir + "/missions/00/build changers in00.txt", std::ios::binary | std::ios::app)
        << "SEGMENT_MUST_OWN_ALL                                                  1\r\n";
    World world(dir, 1, two_rooms(1000));
    world.offer_segment(1);
    world.offer_segment(2);
    check(world.open_segment(Deck::kSub, 1), "from the first, which is all the player's");
    check(!world.can_open(Deck::kSub, 2), "not on from one with a deck missing");
    check(world.open_segment(Deck::kMid, 1) && !world.can_open(Deck::kSub, 2), "still the bio deck");
    world.lock(Deck::kBio, true);
    check(world.can_open(Deck::kSub, 2), "a deck the player may not use is not asked for");
    world.lock(Deck::kBio, false);
    check(world.open_segment(Deck::kBio, 1) && world.open_segment(Deck::kSub, 2), "now all of it is there");
}

// A crate rots by a fiftieth every ten seconds, the first time up to 31 seconds later: after 50 times it is damaged
// goods. Not in the pattern buffer, and rubbish has nothing to lose.
RE_TEST(world_goods_spoil_on_the_floor) {
    World world(made_up_game(), 1, two_rooms(1000));
    world.add_portable({"hard_plan_crate", "vendor", 10, 20, Deck::kSub, 0});
    world.add_portable({"junk", "", 12, 20, Deck::kSub, 0});
    world.buffer.push_back({"hard_plan_crate", "vendor", 0, 0, Deck::kSub, 0});
    const int half = rounds_until(world, [&] { return rot_look(world.portables[0]) > 0; }, 4000);
    check(half >= 60 + 25 * 60 && half <= 246 + 30 * 60, "it shows from the half on: " + std::to_string(half));
    const int gone = half + rounds_until(world, [&] { return world.cargo("damaged_goods_crate") == 1; }, 4000);
    check(gone >= 60 + 49 * 60 && gone <= 246 + 50 * 60, "rotten after " + std::to_string(gone));
    const PortablePlacement& bad = world.portables[0];
    check(bad.x == 10 && bad.y == 20 && bad.content.empty() && world.recycle_value(bad) == 1250 * 25 / 100,
          "where it stood, worth a quarter");
    check(world.cargo("hard_plan_crate", "vendor") == 1 && world.buffer[0].rot == 0, "the pattern buffer keeps");
    check(world.portables[1].type == "junk", "rubbish stays rubbish");
    steps(world, 4000);
    check(world.portables[0].type == "damaged_goods_crate" && world.portables[0].value == 312, "it gets no worse");
}

// The hold stands with its back to a long wall. What lies in it recovers twice as fast as it rotted.
RE_TEST(world_cargo_hold_keeps_goods) {
    World world(made_up_game(), 1, two_rooms(1000));
    const auto fits = [&](int x, int y, int turns) { return world.can_place({"cargo_bay", x, y, Deck::kSub, turns}); };
    check(fits(7, 0, 0) && fits(7, 27, 2), "at either wall");
    check(!fits(7, 0, 2) && !fits(7, 27, 0) && !fits(7, 1, 0) && !fits(7, 26, 2) && !fits(7, 12, 0), "nowhere else");

    const RoomPlacement at{"cargo_bay", 7, 0, Deck::kSub, 0};
    world.add_room(at, room_footprint(at));
    world.add_room({"charger", 12, 6, Deck::kSub, 0}, room_footprint(RoomPlacement{"charger"}));
    const size_t hold = world.rooms().size() - 2;
    check(rounds_until(world, [&] { return world.hold_for(Deck::kSub) == static_cast<int>(hold); }) >= 0, "it works");
    world.add_portable({"hard_plan_crate", "vendor", 10, 20, Deck::kSub, 0});
    check(rounds_until(world, [&] { return world.portables[0].rot > 0.3f; }, 4000) > 0, "half spoiled");
    check(world.beam_in(0) && world.put_down(0, Deck::kSub, 8, 2), "dropped onto the hold");
    const std::vector<StoredCrate>& cargo = world.rooms()[hold].at.cargo;
    check(world.buffer.empty() && world.portables.empty() && cargo.size() == 1, "it is in the shelves");
    check(world.cargo("hard_plan_crate", "vendor") == 1, "and still counts for the script");
    const int better = rounds_until(world, [&] { return cargo[0].crate.rot == 0; }, 4000);
    check(better > 6 * 60 && better <= 9 * 60, "as good as new after " + std::to_string(better));
    steps(world, 4000);
    check(cargo.size() == 1 && cargo[0].crate.type == "hard_plan_crate", "and it stays so");

    check(!world.store(hold, {"junk", ""}) && !world.store(hold, {"damaged_goods_crate", ""}), "no rubbish");
    for (int i = 1; i < kCargoSlots; ++i) check(world.store(hold, {"ore_crate", ""}), "a place each");
    check(!world.store(hold, {"ore_crate", ""}) && world.hold_for(Deck::kSub) < 0, "36 and no more");
    check(world.take_out(hold, cargo[0].slot) && world.buffer.size() == 1 && world.buffer[0].content == "vendor",
          "beamed out of it");
    check(!world.take_out(hold, -1), "no such place");
    check(world.use_up("ore_crate", "") && world.cargo("ore_crate") == kCargoSlots - 2, "one of them used up");

    Bytes file;
    Archive out(file);
    world.archive(out);
    World loaded(made_up_game(), 1, two_rooms(1000));
    Reader reader(file);
    Archive in(reader);
    loaded.archive(in);
    check(loaded.cargo("ore_crate") == kCargoSlots - 2, "saved with the station");
}

// A crate that lies in a hold is brought to its place by the droid, saved and loaded on the way there; an auction
// without bidders gives back what was offered.
RE_TEST(world_cargo_droid_sorts_and_auctions) {
    World world(made_up_game(), 1, two_rooms(1000));
    const RoomPlacement at{"cargo_bay", 7, 0, Deck::kSub, 0};
    world.add_room(at, room_footprint(at));
    world.add_room({"charger", 12, 6, Deck::kSub, 0}, room_footprint(RoomPlacement{"charger"}));
    const size_t hold = world.rooms().size() - 2;
    check(rounds_until(world, [&] { return world.hold_for(Deck::kSub) == static_cast<int>(hold); }) >= 0, "it works");
    check(world.store(hold, {"ore_crate", ""}), "stored");
    const CargoDroid& droid = world.rooms()[hold].droid;
    check(world.rooms()[hold].at.cargo[0].waiting && droid.state == CargoDroid::State::kRest, "not yet in its place");
    check(rounds_until(world, [&] { return droid.state == CargoDroid::State::kStows; }, 300) > 0, "the droid has it");

    Bytes file;
    Archive out(file);
    world.archive(out);
    World loaded(made_up_game(), 1, two_rooms(1000));
    Reader reader(file);
    Archive in(reader);
    loaded.archive(in);
    const Room& after = loaded.rooms()[hold];
    check(after.droid.state == CargoDroid::State::kStows && after.droid.at == droid.at && after.at.cargo[0].waiting,
          "saved on the way");
    check(rounds_until(loaded, [&] { return !after.at.cargo[0].waiting; }, 300) > 0, "and there");
    check(rounds_until(loaded, [&] { return after.droid.state == CargoDroid::State::kRest; }, 300) > 0, "home again");
    const Vec3 shelf = cargo_place(after.at.cargo[0].slot);
    check(std::abs(shelf.x) < 400 && shelf.z < 0, "a place in the shelves");

    // 40 seconds, AUCTION_SECONDS.
    loaded.buffer.push_back({"hard_plan_crate", "vendor"});
    check(!loaded.auction(1) && loaded.auction(0) && loaded.buffer.empty() && loaded.auctions().size() == 1, "offered");
    steps(loaded, 40 * World::kRoundsPerSecond - 1);
    check(loaded.auctions().size() == 1 && loaded.take_unsold() == 0, "it runs");
    steps(loaded, 2);
    check(loaded.auctions().empty() && loaded.take_unsold() == 1 && loaded.cargo("hard_plan_crate", "vendor") == 1 &&
              after.at.cargo.size() == 2,
          "nobody bids: back into the hold");
}

// Scuzzers bring in what has stood on the floor for half a minute.
RE_TEST(world_scuzzers_stow_cargo) {
    World world(made_up_game(), 1, two_rooms(1000));
    add_scuzzer(world, 8, 20);
    world.add_portable({"hard_plan_crate", "vendor", 10, 16, Deck::kSub, 0});
    world.add_portable({"damaged_goods_crate", "", 5, 20, Deck::kSub, 0});
    steps(world, 400);
    check(world.portables.size() == 2, "without a hold everything stays where it is");
    for (const RoomPlacement& at : {RoomPlacement{"cargo_bay", 7, 27, Deck::kSub, 2}})
        world.add_room(at, room_footprint(at));
    const std::vector<StoredCrate>& cargo = world.rooms().back().at.cargo;
    int carried = 0;
    check(rounds_until(
              world,
              [&] {
                  carried += world.scuzzers()[0].load.has_value();
                  return cargo.size() == 1;
              },
              600) > 0,
          "stowed");
    // It has put the crate down behind the open barrier and is on its way out; the droid takes it from there.
    const Room& hold = world.rooms().back();
    check(carried > 0 && world.portables.size() == 1 && cargo[0].waiting, "carried");
    check(hold.droid.barrier == CargoDroid::kBarrierOpen && hold.droid.handed == cargo[0].slot, "through the barrier");
    check(rounds_until(world, [&] { return !cargo[0].waiting; }, 300) > 0, "sorted into the shelves");
    check(rounds_until(world, [&] { return hold.droid.barrier == 0; }, 50) >= 0, "the barrier is shut again");
    check(world.scuzzers()[0].job == Scuzzer::Job::kIdle, "and the scuzzer is done");
    world.add_portable({"ore_crate", "", 10, 16, Deck::kSub, 0});
    steps(world, 170);
    check(world.portables.size() == 2, "a new crate is left alone at first");
    check(rounds_until(world, [&] { return cargo.size() == 2; }, 600) > 0, "then it follows");
}

// A crate no hold takes may lie on the same cell as one that is to be stowed: it stays where it is.
RE_TEST(world_scuzzers_stow_beside_damaged_goods) {
    World world(made_up_game(), 1, two_rooms(1000));
    add_scuzzer(world, 8, 20);
    world.add_room({"cargo_bay", 7, 27, Deck::kSub, 2}, room_footprint({"cargo_bay", 7, 27, Deck::kSub, 2}));
    world.add_portable({"damaged_goods_crate", "", 10, 16, Deck::kSub, 0});
    world.add_portable({"ore_crate", "", 10, 16, Deck::kSub, 0});
    const std::vector<StoredCrate>& cargo = world.rooms().back().at.cargo;
    check(rounds_until(world, [&] { return cargo.size() == 1; }, 600) > 0, "the ore is stowed");
    check(world.portables.size() == 1 && world.portables[0].type == "damaged_goods_crate", "the damaged goods stay");
    steps(world, 100);
    check(world.scuzzers()[0].job == Scuzzer::Job::kIdle && !world.scuzzers()[0].load, "and the arms are empty");
}

RE_TEST(world_scuzzers_recharge) {
    const std::string dir = made_up_game();
    // The battery loses 2 a second and the condition 1, as the scuzzer's row of the moods file says.
    check(battery_after(dir, 600) == 9800 * 100000 + 9900, "a hundred seconds");

    // Enough for the node's helpings until the battery is half empty.
    MissionStart start = two_rooms(5000);
    start.rooms.push_back({"charger", 8, 8, Deck::kSub, 0});
    World world(dir, 1, start);
    add_scuzzer(world, 8, 28);
    // Half of 10000 at 2 a second are 2500 seconds.
    const int low = rounds_until(world, [&] { return world.scuzzers()[0].job == Scuzzer::Job::kCharge; }, 20000);
    check(low > 14990 && low < 15020, "it goes to charge after " + std::to_string(low));
    const int stored = world.energy.stored;
    check(rounds_until(world, [&] { return world.scuzzers()[0].battery == 10000; }) > 0, "charged");
    check(world.scuzzers()[0].condition == 10000, "and mended");
    // 200 for the battery and 200 for the repair; the node takes its 40 besides.
    check(stored - world.energy.stored >= 400 && stored - world.energy.stored <= 440,
          "paid " + std::to_string(stored - world.energy.stored));
}

RE_TEST(world_berth_with_five_bunks) {
    MissionStart start = two_rooms(5000);
    start.portables = {{"hard_plan_crate", "berth", 6, 6, Deck::kSub, 0}};
    World world(made_up_game(), 1, start);
    check(world.beam_in(0), "beamed in");

    RoomPlacement plan{"berth", 1, 21, Deck::kSub, 0, 2, 5};
    check(!world.can_place(plan), "two cells are too narrow");
    plan.along = 5;
    check(world.can_place(plan), "five by five");
    check(!world.can_place({"berth", 1, 15, Deck::kSub, 0, 5, 5}), "over the collector");
    check(!world.unpack(0, 1, 21, Deck::kSub, 0), "a plan of free size is built from its drawing");

    const Fitting door{"door", 3, 25, 2};
    plan.fittings = {door};
    check(!can_fit(plan, {"door", 3, 24, 2}), "a door stands on its wall");
    check(!can_fit(plan, {"bunk", 1, 25, 0}), "the entrance of a bunk is inside");
    check(!world.build(0, plan), "no bunk yet");
    for (int i = 0; i < 4; ++i) {
        const Fitting bunk{"bunk", 1 + i, 21, 0};
        check(can_fit(plan, bunk), "a bunk");
        plan.fittings.push_back(bunk);
    }
    check(!can_fit(plan, {"bunk", 1, 22, 0}), "on the entrance of another");
    check(world.price(plan) == 2400, "four bunks and the door");
    check(world.build(0, plan) && world.energy.stored == 2600 && world.buffer.empty(), "placed");
    add_scuzzer(world, 8, 20);
    check(rounds_until(world, [&] { return world.count("berth") == 1; }) > 0, "built");
    check(world.count("berth") == 1 && world.fitted("bunk") == 4 && world.room_at(Deck::kSub, 5, 25), "it stands");

    std::vector<Fitting> more = plan.fittings;
    more.push_back({"bunk", 5, 21, 0});
    int stored = world.energy.stored;  // the node has taken its share while the scuzzer built
    check(world.refit(2, more) && world.energy.stored == stored - 500 && world.fitted("bunk") == 5, "the fifth bunk");
    more.pop_back();
    stored = world.energy.stored;
    check(world.refit(2, more) && world.energy.stored == stored + 125, "recycled");
    check(!world.refit(2, {door}) && !world.refit(0, more), "not without a bunk, and no fixed room");
    world.energy.stored = 499;
    more.push_back({"bunk", 5, 21, 0});
    check(!world.refit(2, more) && world.energy.stored == 499 && world.fitted("bunk") == 4, "too dear");
}

// The rooms of mission 1's first act, built the way a player does it, and then the salt hogs come.
RE_TEST(world_peeps_use_the_basic_rooms) {
    MissionStart start = two_rooms(60000);
    World world(made_up_game(), 1, start);
    add_scuzzer(world, 8, 28);
    add_scuzzer(world, 9, 28);
    const auto unpack = [&](const char* room, int x, int y) {
        world.buffer.push_back({"hard_plan_crate", room, 0, 0, Deck::kSub, 0});
        check(world.unpack(world.buffer.size() - 1, x, y, Deck::kSub, 0), std::string("unpacked ") + room);
    };
    unpack("port", 8, 2);
    unpack("vendor", 12, 20);
    unpack("charger", 10, 26);
    RoomPlacement berth{"berth", 1, 24, Deck::kSub, 0, 5, 5};
    berth.fittings = {{"door", 3, 24, 0}};
    for (int i = 0; i < 5; ++i) berth.fittings.push_back({"bunk", 1 + i, 28, 2});
    world.buffer.push_back({"hard_plan_crate", "berth", 0, 0, Deck::kSub, 0});
    check(world.can_place(berth), "room for the berth");
    check(world.build(world.buffer.size() - 1, berth), "the berth");
    check(rounds_until(world, [&] { return world.fitted("bunk") == 5; }, 8000) >= 0, "the berth stands");
    check(world.peeps().empty(), "nobody comes before the script turns arrivals on");
    unpack("lavotron", 12, 9);
    world.set_arrivals("salt_hog", 20, 4);

    bool toilet = false, meal = false, sleep = false, charge = false;
    std::map<int, Peep> before;
    int battery = 0;
    const int all = rounds_until(
        world,
        [&] {
            for (const Peep& p : world.peeps()) {
                const auto was = before.find(p.number);
                if (was != before.end() && p.target >= 0) {
                    const std::string& room = world.rooms()[static_cast<size_t>(p.target)].at.type;
                    toilet |= room == "lavotron" && p.needs[kToilet] > was->second.needs[kToilet];
                    meal |= room == "vendor" && p.needs[kNourishment] > was->second.needs[kNourishment];
                    sleep |= room == "berth" && p.needs[kSleep] > was->second.needs[kSleep];
                }
                before[p.number] = p;
                check(!world.room_at(p.deck, p.x, p.y) || world.room_at(p.deck, p.x, p.y)->at.type == "berth",
                      "it walks around the rooms");
            }
            charge |= world.scuzzers()[0].battery > battery + 100 && battery;
            battery = world.scuzzers()[0].battery;
            return toilet && meal && sleep && charge && world.departed() > 0;
        },
        40000);
    check(all >= 0, std::string("lavotron ") + (toilet ? "1" : "0") + " vendor " + (meal ? "1" : "0") + " berth " +
                        (sleep ? "1" : "0") + " charger " + (charge ? "1" : "0") + " departed " +
                        std::to_string(world.departed()));
    for (const Room& room : world.rooms())
        if (room.at.type != "collector" && room.at.type != "collector_node")
            check(room.uses > 0, "used: " + room.at.type);
    check(world.arrived() > 4 && world.peep_count("salt_hog") <= 4, "as many as the script allows");
}

// The sick guest of mission 1: body 6000 and disease 3. A Grey heals it in one treatment, for 50 energy; the guest
// pays 200.
RE_TEST_DATA(world_illness_and_cure) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    World alone(dir, 1, start);
    Guest guest{"zedem_monk", false};
    guest.needs[kBody] = 6000, guest.disease = 3, guest.transport = 2;
    alone.add_peep(guest);
    int seconds = 0;
    for (; !alone.peeps().empty() && seconds < 2000; ++seconds) steps(alone, World::kRoundsPerSecond);
    check(alone.deaths(0) == 1 && alone.deaths(1) == 1 && alone.cured(0) == 0, "untreated it dies");
    check(seconds > 60 && seconds < 2000, "after " + std::to_string(seconds) + " s");

    // Without a sick bay the ill carry on like anybody: fed up, they go instead of standing about.
    World without(dir, 1, start);
    Guest fed_up = guest;
    fed_up.needs[kMind] = 1;
    without.add_peep(fed_up);
    steps(without, World::kRoundsPerSecond);
    check(without.peeps().at(0).job == Peep::Job::kLeave, "fed up it sets off to leave");

    World world(dir, 1, start);
    const RoomPlacement bay{"sick_bay", 4, 3, Deck::kSub, 0, 5, 5, {{"door", 6, 7, 2}, {"health_charts", 6, 4, 0}}};
    world.add_room(bay, room_footprint(bay));
    world.add_peep({"grey", true, {3, 0, 0}});
    world.add_peep(guest);
    int treated = 0;
    const auto count = [&] {
        for (const PriceTag& tag : world.price_tags()) treated += tag.amount == -50 && tag.round == world.round();
    };
    for (int round = 0; round < 3000 && !world.cured(0); ++round) steps(world, 1), count();
    check(world.cured(0) == 1 && world.cured(1) == 1 && world.deaths(0) == 0, "cured");
    check(treated == 1 && world.price_tags().size() >= 2 && world.price_tags()[1].amount == 200, "one treatment");
    check(world.peep(2)->disease == 0 && world.peep(2)->needs[kBody] > 9000, "and healthy");

    // A salt hog gets 2000 a time and needs more than one.
    guest = {"salt_hog", false};
    guest.needs[kBody] = 3000, guest.disease = 3;
    world.add_peep(guest);
    for (int round = 0; round < 3000 && world.cured(0) < 2; ++round) steps(world, 1), count();
    check(world.cured(0) == 2 && treated >= 3, "treatments: " + std::to_string(treated));
}

// Nobody lies in a sick bay for good because no doctor comes (the exe, 0x478F20 and 0x4796E0): without one there is no
// place for a patient, and who waits on a couch when the last one goes gets up again. Untreated it leaves or dies.
RE_TEST_DATA(world_patient_without_a_doctor) {
    const std::string dir = game_dir + "/app";
    const RoomPlacement bay{
        "sick_bay", 4, 3, Deck::kSub,
        0,          5, 5, {{"door", 6, 7, 2}, {"health_charts", 6, 4, 0}, {"waiting_couch", 4, 5, 0}}};
    const auto patient = [](int body, int mind) {
        Guest guest{"zedem_monk", false};
        guest.needs.fill(9000);
        guest.needs[kBody] = body, guest.needs[kMind] = mind;
        guest.disease = 3;
        return guest;
    };
    const auto lying = [](const World& world) {
        return std::count_if(world.peeps().begin(), world.peeps().end(), [](const Peep& p) { return p.patient; });
    };
    for (const bool fed_up : {false, true}) {
        World world(dir, 1, load_mission(dir, 1));
        world.add_room(bay, room_footprint(bay));
        world.add_peep(patient(fed_up ? 9000 : 6000, fed_up ? 1 : 9000));
        bool lay = false, sets_off = false;
        int seconds = 0;
        for (; !world.peeps().empty() && seconds < 2000; ++seconds) {
            steps(world, World::kRoundsPerSecond);
            lay = lay || lying(world);
            for (const Peep& p : world.peeps()) sets_off = sets_off || p.job == Peep::Job::kLeave;
        }
        check(!lay && world.peeps().empty(), "no doctor, no patient: gone after " + std::to_string(seconds) + " s");
        // This station has no port, so who sets off to leave dies here as well.
        check(world.deaths(0) == 1 && (sets_off || !fed_up), fed_up ? "fed up it sets off to leave" : "it dies");
    }

    World world(dir, 1, load_mission(dir, 1));
    world.add_room(bay, room_footprint(bay));
    world.add_peep({"grey", true, {0, 0, 0}});
    const int bay_number = static_cast<int>(world.rooms().size()) - 1;
    for (int round = 0; round < 3000 && !world.at_piece(bay_number, 1, false); ++round) steps(world, 1);
    for (int i = 0; i < 2; ++i) world.add_peep(patient(9000, 9000));
    for (int round = 0; round < 3000 && !world.at_piece(bay_number, 2, true); ++round) steps(world, 1);
    const Peep* const waits = world.at_piece(bay_number, 2, true);
    check(waits, "one waits on the couch");
    if (!waits) return;
    world.peep(1)->needs[kBody] = 0;  // the doctor dies
    steps(world, 60);
    check(!world.peep(1) && world.peeps().size() == 2 && !lying(world), "both get up and go");

    // A new doctor, and it comes back.
    world.add_peep({"grey", true, {3, 0, 0}});
    for (int round = 0; round < 6000 && world.cured() < 2; ++round) steps(world, 1);
    check(world.cured() == 2, "with a doctor again both are cured: " + std::to_string(world.cured()));

    // The only doctor falls ill: it is not its own, and works on.
    World alone(dir, 1, load_mission(dir, 1));
    alone.add_room(bay, room_footprint(bay));
    alone.add_peep({"grey", true, {0, 0, 0}});
    for (int round = 0; round < 3000 && !alone.at_piece(bay_number, 1, false); ++round) steps(alone, 1);
    alone.peep(1)->disease = 3;
    steps(alone, 5 * World::kRoundsPerSecond);
    check(alone.at_piece(bay_number, 1, false) && !lying(alone), "an ill Grey does not treat itself");
}

// The droid of the health charts: it waits above them, comes down to the doctor, treats the patient over its head and
// is home again before the patient may go.
RE_TEST_DATA(world_medidroid_flies) {
    const std::string dir = game_dir + "/app";
    const RoomPlacement bay{"sick_bay", 4, 3, Deck::kSub, 0, 5, 5, {{"door", 6, 7, 2}, {"health_charts", 6, 4, 0}}};
    using State = Medidroid::State;
    // Rounds from the call to the cure, by the doctor's skill.
    const auto treat = [&](int skill, bool dies) {
        World world(dir, 1, load_mission(dir, 1));
        world.add_room(bay, room_footprint(bay));
        world.add_peep({"grey", true, {skill, 0, 0}});
        Guest guest{"zedem_monk", false};
        guest.needs[kBody] = 6000, guest.disease = 3;
        world.add_peep(guest);
        const std::array<int, 3> home = medidroid_home(bay.fittings[1]);
        const auto droid = [&] { return world.rooms().back().medidroids.at(1); };
        std::vector<State> states{State::kHome};
        int rounds = 0, fastest = 0;
        for (int round = 0; round < 3000 && !world.cured(); ++round) {
            steps(world, 1);
            const Medidroid m = droid();
            if (m.state != states.back()) states.push_back(m.state);
            rounds += m.state != State::kHome;
            for (size_t i = 0; i < 3; ++i) fastest = std::max(fastest, std::abs(m.at[i] - m.before[i]) / 256);
            if (m.state == State::kTreats && m.count == 45) {
                const Peep& patient = *world.peep(m.patient);
                check(!patient.resident && m.at[2] / 256 == peep_size("zedem_monk").height, "over the patient's head");
                if (dies) world.peep(m.patient)->needs[kBody] = 0;
            }
            if (dies && states.size() > 4) {
                check(states.back() == State::kReturns && droid().patient == -1, "the patient dies, it breaks off");
                return 0;
            }
        }
        check(states == std::vector<State>{State::kHome, State::kCalled, State::kDiagnosis, State::kTreats,
                                           State::kReturns, State::kHome},
              "one after the other");
        check(droid().at == home, "home again");
        check(fastest > 30 && fastest <= 40, "never more than 40 units a round: " + std::to_string(fastest));
        return rounds;
    };
    const int slow = treat(0, false), quick = treat(5, false);
    check(slow - quick == 10, "a better doctor is quicker: " + std::to_string(slow) + ", " + std::to_string(quick));
    treat(3, true);
}

// What a treatment uses up, and what a visitor pays for it.
RE_TEST_DATA(world_treatment_is_paid) {
    const std::string dir = game_dir + "/app";
    const RoomPlacement bay{"sick_bay", 4, 3, Deck::kSub, 0, 5, 5, {{"door", 6, 7, 2}, {"health_charts", 6, 4, 0}}};
    struct Paid {
        std::vector<int> amounts;
        int money, crates;
    };
    const auto treat = [&](int energy, int mind, bool crate) {
        World world(dir, 1, load_mission(dir, 1));
        world.add_room(bay, room_footprint(bay));
        world.energy.stored = energy;
        if (crate) world.buffer.push_back({"medical_supply_crate", "", 0, 0});
        world.add_peep({"grey", true, {3, 0, 0}});
        Guest guest{"zedem_monk", false};
        guest.needs[kBody] = 6000, guest.needs[kMind] = mind, guest.disease = 3;
        world.add_peep(guest);
        const int before = world.peep(2)->money;
        Paid paid;
        for (int round = 0; round < 3000 && !world.cured(); ++round) steps(world, 1);
        check(world.cured() == 1 && world.peep(2)->disease == 0, "cured");
        for (const PriceTag& tag : world.price_tags())
            if (tag.round == world.round()) paid.amounts.push_back(tag.amount);
        paid.money = before - world.peep(2)->money;
        paid.crates = static_cast<int>(world.buffer.size());
        if (crate) check(world.rooms().back().units == 19, "the crate lasts for 19 more");
        return paid;
    };
    const Paid plain = treat(10000, 3000, false);
    check(plain.amounts == std::vector<int>{-50, 200} && plain.money == 200, "50 energy for it, 200 from the visitor");
    const Paid glad = treat(10000, 10000, false);
    check(glad.amounts.size() == 3 && glad.amounts[2] > 40 && glad.amounts[2] <= 80 &&
              glad.money == 200 + glad.amounts[2],
          "in a good mood it adds something");
    const Paid stocked = treat(10000, 3000, true);
    check(stocked.amounts == std::vector<int>{200} && stocked.crates == 0, "a crate from the buffer goes first");
    const Paid broke = treat(0, 3000, false);
    check(broke.amounts.empty() && broke.money == 0, "without energy it is cured and pays nothing");
}

// Too weak for the droid alone: without a piece of furniture for the hard cases the patient leaves the sick bay as ill
// and in a bad mood, with any of the three it is healed in the same visit.
RE_TEST_DATA(world_hard_cases_need_furniture) {
    const std::string dir = game_dir + "/app";
    for (const std::string piece : {"", "dispenser", "medi_bed", "x_ray_machine"}) {
        World world(dir, 1, load_mission(dir, 1));
        RoomPlacement bay{"sick_bay", 4, 3, Deck::kSub, 0, 5, 5, {{"door", 6, 7, 2}, {"health_charts", 6, 3, 0}}};
        if (piece == "dispenser") bay.fittings.push_back({piece, 7, 3, 0});
        if (piece == "medi_bed") bay.fittings.push_back({piece, 5, 5, 0});
        if (piece == "x_ray_machine") bay.fittings.push_back({piece, 6, 5, 0});
        world.add_room(bay, room_footprint(bay));
        world.add_peep({"grey", true, {3, 0, 0}});
        Guest guest{"salt_hog", false};
        guest.needs[kBody] = 3000, guest.disease = 3;
        world.add_peep(guest);
        const int mind = world.peep(2)->needs[kMind], bay_number = static_cast<int>(world.rooms().size()) - 1;
        int paid = 0;
        bool moved = false, inside = false, left = false;
        for (int round = 0; round < 6000 && !left; ++round) {
            steps(world, 1);
            for (const PriceTag& tag : world.price_tags()) paid += tag.amount == -50 && tag.round == world.round();
            moved = moved || (!piece.empty() && world.at_piece(bay_number, 2, false));
            left = inside && !world.at_piece(bay_number, 1, true) && world.peep(2)->place < 0;
            inside = inside || world.at_piece(bay_number, 1, true);
        }
        const std::string which = piece.empty() ? "no furniture" : piece;
        check(left && paid == 1, "one visit, paid once: " + which);
        check(world.cured() == !piece.empty() && (world.peep(2)->disease == 0) == !piece.empty(), "healed: " + which);
        if (piece.empty()) check(world.peep(2)->needs[kMind] < mind - 500, "and it is angry");
        check(moved == !piece.empty(), "the doctor goes along");
    }
}

// Space plague passes on in chats, radiation sickness does not. In mission 1 vermin bring nothing.
RE_TEST_DATA(world_diseases_are_contagious) {
    const std::string dir = game_dir + "/app";
    const auto ill = [&](int disease) {
        World world(dir, 1, load_mission(dir, 1));
        for (int i = 0; i < 12; ++i) {
            Guest guest{"salt_hog", true};
            guest.needs.fill(9900);
            if (i < 3) guest.disease = disease;
            world.add_peep(guest);
        }
        int most = 0, chats = 0, others = 0;
        for (int round = 0; round < 600 * World::kRoundsPerSecond; ++round) {
            steps(world, 1);
            int now = 0;
            for (const Peep& p : world.peeps()) {
                others += p.disease && p.disease != disease;
                now += p.disease != 0, chats += p.partner != 0;
            }
            most = std::max(most, now);
        }
        check(chats > 0 && !others, "they talk to each other, and nobody gets another one");
        return most;
    };
    const int plague = ill(3), radiation = ill(6);
    check(plague > 3, "space plague: " + std::to_string(plague));
    check(radiation == 3, "radiation sickness: " + std::to_string(radiation));
}

RE_TEST_DATA(world_patients_explode) {
    const std::string dir = game_dir + "/app";
    for (const int disease : {kExplodyHead, 3}) {
        World world(dir, 1, load_mission(dir, 1));
        Guest guest{"salt_hog", false};
        guest.needs[kBody] = 2000, guest.disease = disease;
        world.add_peep(guest);
        const int number = world.peeps()[0].number;
        int strength = 0;
        while (world.peep(number)) strength = world.peep(number)->strength, steps(world, 1);
        check(world.deaths() == 1 && strength > 100, "it dies, and the skin shows it");
        check(world.bursts().size() == (disease == kExplodyHead ? 1u : 0u), "bursts: " + std::to_string(disease));
        if (disease != kExplodyHead) continue;
        check(world.bursts()[0].race == "salt_hog" && world.bursts()[0].disease == disease, "its pieces");
        steps(world, kBurstRounds - 1);
        check(world.bursts().size() == 1, "they fly");
        steps(world, 1);
        check(world.bursts().empty(), "and are gone");
    }
}

RE_TEST_DATA(world_vermin_grow_from_litter) {
    const std::string dir = game_dir + "/app";
    constexpr int kSecond = World::kRoundsPerSecond;
    MissionStart start;
    World world(dir, 2, start);
    world.drop_litter(Deck::kSub, 8, 20);
    steps(world, 119 * kSecond);
    check(world.vermin().empty(), "not at once");
    steps(world, 66 * kSecond);
    check(world.vermin().size() == 1, "one after two to three minutes");
    const Vermin born = world.vermin()[0];
    steps(world, 60 * kSecond);
    check(world.vermin().size() == 1 && (world.vermin()[0].x != born.x || world.vermin()[0].y != born.y), "it wanders");

    // In mission 2 whoever talks to it falls ill, with something that vermin bring there.
    for (int i = 0; i < 6; ++i) {
        Guest guest{"salt_hog", true};
        guest.needs.fill(9900);
        world.add_peep(guest);
    }
    const auto sick = [&] {
        return std::find_if(world.peeps().begin(), world.peeps().end(), [](const Peep& p) { return p.disease; });
    };
    for (int round = 0; round < 280 * kSecond && sick() == world.peeps().end(); ++round) steps(world, 1);
    check(sick() != world.peeps().end(), "vermin infect");
    if (sick() != world.peeps().end()) {
        const int disease = sick()->disease;
        check(disease == 2 || disease == 3 || disease == 5, "with " + std::to_string(disease));
    }

    // Alone with its litter: it goes after 400 seconds, and the next comes six to seven minutes after the first.
    World alone(dir, 2, start);
    alone.drop_litter(Deck::kSub, 8, 20);
    int most = 0, gone = 0;
    for (int round = 0; round < 1200 * kSecond; ++round) {
        const size_t before = alone.vermin().size();
        steps(alone, 1);
        gone += alone.vermin().size() < before;
        most = std::max(most, static_cast<int>(alone.vermin().size()));
    }
    check(gone == 2 && most <= 2, "they do not stay: " + std::to_string(gone) + ", at most " + std::to_string(most));
}

RE_TEST(world_hire_and_fire) {
    MissionStart start = two_rooms(10000);
    World world(made_up_game(), 1, start);
    world.set_arrivals("salt_hog", 2, 1);
    steps(world, 60);
    check(world.peeps().empty(), "nobody without a port");
    world.add_room({"port", 8, 2, Deck::kSub, 0}, {4, 4});
    check(rounds_until(world, [&] { return world.peep_count("salt_hog") == 1; }) >= 0, "arrived");
    const int number = world.peeps()[0].number;
    const std::array<int, 3> talent = world.peeps()[0].talent;
    const int sum = talent[0] + talent[1] + talent[2], price = 25 * sum * sum + 50;
    check(std::all_of(talent.begin(), talent.end(), [](int t) { return t >= 0 && t <= 5; }), "drawn, 0 to 5");
    check(world.resident_count() == 0 && world.hire_price(world.peeps()[0]) == price, "a visitor, 25 x sum x sum + 50");

    world.energy.stored = price - 1;
    check(!world.hire(number) && !world.fire(number) && world.energy.stored == price - 1, "too dear, and no resident");
    world.energy.stored = 10000;
    int mind = world.peep(number)->needs[kMind];
    check(world.hire(number) && !world.hire(number), "hired once");
    check(world.resident_count() == 1 && world.energy.stored == 10000 - price, "paid");
    check(world.peep(number)->needs[kMind] == mind + 500, "glad");

    // A resident pays nothing and stays without money.
    world.add_room({"vendor", 12, 20, Deck::kSub, 0}, {3, 3});
    world.peep(number)->money = 0;
    world.peep(number)->needs[kNourishment] = 100;
    check(rounds_until(world, [&] { return world.peep(number)->needs[kNourishment] > 4000; }) >= 0, "fed for nothing");

    mind = world.peep(number)->needs[kMind];
    check(world.fire(number) && !world.fire(number) && world.resident_count() == 0, "fired");
    check(world.peep(number)->needs[kMind] == mind - 7000, "upset");
    // A visitor without money leaves when it needs something that costs.
    world.set_arrivals("salt_hog", 1000000, 1);
    world.peep(number)->needs[kNourishment] = 100;
    check(rounds_until(world, [&] { return !world.peep(number); }) >= 0 && world.departed() == 1, "gone");
    check(!world.hire(number), "nobody to hire");
}

// Residents get better with time, feel worth more than their rank then, and a promotion settles that.
RE_TEST(world_promotion) {
    World world(made_up_game(), 1, two_rooms(100000));
    Guest guest;
    guest.race = "salt_hog", guest.talent = {2, 1, 2};
    world.add_peep(guest);
    const int number = world.peeps()[0].number;
    const auto peep = [&]() -> Peep& { return *world.peep(number); };
    check(!world.promote(number), "a visitor has no rank");
    check(world.promote_price(peep()) == (25 * 9 + 50) / 10, "a tenth of what a peep of rank 1 costs");
    check(expected_rank(peep()) == 1, "worth the mean of its talents");
    check(world.hire(number), "hired");

    const auto fun_lost = [&] {
        // Nothing in the station gives or takes fun, so only its rank does.
        const int before = peep().needs[kFun];
        steps(world, 6 * World::kRoundsPerSecond);
        return before - peep().needs[kFun];
    };
    check(fun_lost() == 6 * 3, "it minds one rank too few every second");
    int stored = world.energy.stored = 26, mind = peep().needs[kMind] = 5000;
    check(!world.promote(number) && peep().rank == 0, "too dear");
    stored = world.energy.stored = 1000;
    check(world.promote(number) && peep().rank == 1, "promoted");
    check(world.energy.stored == stored - 27 && peep().needs[kMind] == mind + 500, "paid, and as glad as when hired");
    check(world.promote_price(peep()) == (25 * 36 + 50) / 10, "the next one is dearer");
    check(fun_lost() == 0, "content");

    // After twenty minutes at the latest it has learnt something.
    peep().needs.fill(kNeedMost);
    const int minute = 60 * World::kRoundsPerSecond, from = world.round();
    const auto sum = [&] { return peep().talent[0] + peep().talent[1] + peep().talent[2]; };
    check(rounds_until(
              world,
              [&] {
                  peep().needs.fill(kNeedMost);
                  return sum() == 6;
              },
              21 * minute) >= 0,
          "learnt");
    check(world.round() - from >= 9 * minute, "not before ten");
    check(expected_rank(peep()) == 2, "worth more now");

    world.energy.stored = 100000;
    while (peep().rank < kRankMost) check(world.promote(number), "up to the highest");
    check(!world.promote(number) && expected_rank(peep()) == kRankMost, "and no further");
}

// One toilet and three who need it: one is in, the others stand in a line and come in the order of arrival.
RE_TEST(world_peeps_queue_in_a_line) {
    World world(made_up_game(), 1, two_rooms(10000));
    world.add_room({"port", 8, 2, Deck::kSub, 0}, {4, 4});
    world.add_room({"lavotron", 12, 9, Deck::kSub, 0}, {2, 3});
    for (int i = 0; i < 3; ++i) world.add_peep({"salt_hog", true, {5, 0, 2}});
    check(world.peeps()[0].talent == std::array<int, 3>{5, 0, 2}, "as the script places it");
    for (const Peep& p : world.peeps()) world.peep(p.number)->needs[kToilet] = 100;

    const auto waiting = [&] {
        std::vector<const Peep*> out;
        for (const Peep& p : world.peeps())
            if (p.job == Peep::Job::kGo && p.since >= 0) out.push_back(&p);
        std::sort(out.begin(), out.end(), [](const Peep* a, const Peep* b) {
            return std::pair(a->since, a->number) < std::pair(b->since, b->number);
        });
        return out;
    };
    int first = 0, second = 0;
    check(rounds_until(world,
                       [&] {
                           const std::vector<const Peep*> line = waiting();
                           if (line.size() != 2) return false;
                           first = line[0]->number, second = line[1]->number;
                           return line[0]->x != line[1]->x || line[0]->y != line[1]->y;
                       }) >= 0,
          "two wait, each on a cell of its own");
    int served = 0;
    check(rounds_until(world,
                       [&] {
                           const Peep &a = *world.peep(first), &b = *world.peep(second);
                           if (!served && a.job == Peep::Job::kUse) served = first;
                           if (!served && b.job == Peep::Job::kUse) served = second;
                           return b.job == Peep::Job::kUse;
                       }) >= 0,
          "both get in");
    check(served == first, "the first in the line first");
}

// The applications: the same for the same peep, all four parts filled for every race, different between peeps.
RE_TEST_DATA(world_applications) {
    const Applications applications(game_dir + "/app", "English");
    for (const char* race :
         {"salt_hog", "grey", "gor", "targ", "karmarama", "zedem_monk", "turraken", "siren", "gem_slug"}) {
        std::set<std::string> names;
        bool filled = true, same = true;
        int most = 0;
        for (int number = 1; number <= 300; ++number) {
            const Cv cv = applications.of(race, number);
            filled &= !cv.name.empty() && !cv.planet.empty() && !cv.crime.empty() && !cv.likes.empty();
            same &= applications.of(race, number).name == cv.name && applications.of(race, number).likes == cv.likes;
            names.insert(cv.name);
            most = std::max(most, static_cast<int>(std::count(cv.likes.begin(), cv.likes.end(), ';')) + 1);
        }
        check(filled && same, std::string(race) + ": complete and always the same");
        check(names.size() > 40 && most >= 3, std::string(race) + ": " + std::to_string(names.size()) + " names");
    }
    // The record is drawn last (or right before the planet), so a criminal differs in nothing else.
    const Cv honest = applications.of("salt_hog", 7), thief = applications.of("salt_hog", 7, 4);
    check(honest.name == thief.name && honest.planet == thief.planet && honest.crime != thief.crime,
          "a criminal record");
    check(applications.of("nobody", 1).name.empty(), "an unknown race has none");
}

// A computer administrator has its own part of the station and its own script; "multitrigger" runs in every script and
// "array own...deck" numbers the holder.
RE_TEST(world_computer_administrators_have_their_own_part_and_script) {
    const std::string dir = made_up_game();
    make_folder(dir + "/missions/02");
    write(dir + "/missions/02/build changers in02.txt",
          "BUILD SLONGS:\r\nAI_PLAYERS 1\r\nAI_PLAYER1_RACE 11\r\nPLAYER_1_SEGMENT 4\r\nPLAYER_2_SEGMENT 5\r\n");
    write(dir + "/missions/02/mish02.txt",
          ":autorun\nif\nthen\n unlock 3\n unlock 5\n disable\nend\n"
          ":look\nif\nthen\n set mine (array ownsubdeck 4)\n set theirs (array ownbiodeck 5)\n"
          " set nobodys (array ownsubdeck 3)\n set all decksegmentcount\n set seats players\n set flesh human\nend\n"
          ":greeting\nif\n 0\nthen\n set greeted 1\nend\n");
    write(dir + "/missions/02/mish02-2.txt",
          ":autorun\nif\nthen\n place_room 2 13 1 1 sub_deck collector east\n set energy 700\n disable\nend\n"
          ":hello\nif\nthen\n multitrigger :greeting\n set mine (array ownsubdeck 5)\n set flesh human\n disable\nend\n"
          ":greeting\nif\n 0\nthen\n set greeted 2\nend\n");
    World world(dir, 2, load_mission(dir, 2));
    MissionRun script(dir, 2);
    check(script.opponents().size() == 1, "one computer administrator");
    const MissionRun& other = *script.opponents()[0];
    check(other.race() == "turakken", other.race());
    world.step();
    script.step(world);
    check(world.first_segment() == 4 && other.station().first_segment() == 5, "each in its segment");
    check(other.station().rooms().size() == 1 && world.rooms().empty(), "its room is its own");
    check(other.station().energy.stored == 700 && world.energy.stored == 0, "and its energy");
    check(other.station().round() == world.round(), "it runs along");
    check(script.variable("mine") == 1 && script.variable("theirs") == 2 && script.variable("nobodys") == 0,
          "the holders by number");
    check(other.variable("mine") == 2, "the same for the computer");
    check(script.variable("all") == 6 && script.variable("seats") == 2, "both have three decks");
    check(script.variable("flesh") == 1 && other.variable("flesh") == 0, "who is human");
    check(script.variable("greeted") == 1 && other.variable("greeted") == 2, "multitrigger reaches both");
    check(world.can_open(Deck::kSub, -1) && !world.can_open(Deck::kSub, 1), "a held segment is not to be had");

    const auto state = [](World& w, MissionRun& s) {
        Bytes out;
        Archive a(out);
        w.archive(a);
        s.archive(a);
        return out;
    };
    const Bytes saved = state(world, script);
    World loaded(dir, 2, load_mission(dir, 2));
    MissionRun again(dir, 2);
    Reader in(saved);
    Archive a(in);
    loaded.archive(a);
    again.archive(a);
    check(in.done() && state(loaded, again) == saved, "a saved game carries both");
    check(!loaded.can_open(Deck::kSub, 1) && again.opponents()[0]->station().energy.stored == 700, "as they were");
}
