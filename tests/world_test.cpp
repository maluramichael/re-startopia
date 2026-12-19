#include <windows.h>

#include <fstream>
#include <stdexcept>
#include <string>
#include <tuple>

#include <re/test.h>

#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

void write(const std::string& path, const char* text) {
    std::ofstream(path, std::ios::binary) << text;
}

// A game folder with made-up class data for eight rooms; mission 1 makes the node's energy dearer.
std::string made_up_game() {
    char temp[MAX_PATH];
    check(GetTempPathA(MAX_PATH, temp) > 0, "temp folder");
    const std::string dir = std::string(temp) + "startopia_world";
    for (const char* sub : {"", "/missions", "/missions/00", "/missions/01"}) CreateDirectoryA((dir + sub).c_str(), 0);
    write(
        dir + "/missions/00/Class Data In00.txt",
        "// comment\r\n[ROOM Collector]\r\nRunningCostPerMapSquare = -100\r\nCostToBuild = 50000\r\n"
        "[ROOM Collector Node]\r\nRunningCostPerMapSquare = -5000\r\n"
        "[ROOM Cargo Bay]\r\nRunningCostPerMapSquare = 100\r\n"
        "[ROOM Port]\r\nRunningCostPerMapSquare = 1\r\n[ROOM Charger]\r\nRunningCostPerMapSquare = 0\r\n"
        "[ROOM Vendor]\r\nRunningCostPerMapSquare = 50\r\n[ROOM Lavotron]\r\nRunningCostPerMapSquare = 50\r\n"
        "[ROOM Berth]\r\nRunningCostPerMapSquare = 50\r\nCostToAddDoor = 400\r\n"
        "[FURN Bunk]\r\nCostToBuyFurniture = 500\r\nRecycleValue = 125\r\n[DISEASE Cold]\r\nContagion = 5.000000\r\n");
    write(dir + "/missions/00/build changers in00.txt",
          "BUILD MODIFIER DATA\r\nBUILD SLONGS:\r\n"
          "COLLECTOR_NODE_SPEND          What a node takes: each time.          25\r\n"
          "COLLECTOR_NODE_STORE                                                 30\r\n"
          "ROOM_MIN_SIZE     Smallest a room is allowed to be                    3\r\n"
          "ROOM_MAX_SIZE     Largest a room is allowed to be                    16\r\n");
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

RE_TEST(world_reads_class_data_and_tuning) {
    const ClassData data = load_class_data(made_up_game(), 1);
    check(data.room("collector").running_cost_per_square == -100 && data.room("collector").cost_to_build == 50000,
          "collector");
    check(data.room("collector_node").running_cost_per_square == -5000, "a name of two words");
    check(data.classes.at("furn bunk").cost_to_buy_furniture == 500, "furniture");
    check(data.classes.count("disease cold") == 0, "diseases are left out");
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
    check(refused({"disco", 20, 1, Deck::kSub, 0}), "a room without class data");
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
    check(!world.can_place({"disco", 5, 5, sub, 0}), "an unknown room");
}

RE_TEST(world_crates_go_through_the_buffer) {
    MissionStart start = two_rooms(1000);
    start.locked_decks = {Deck::kMid};
    start.portables = {{"scutter_crate", "1", 6, 6, Deck::kSub, 0}, {"hard_plan_crate", "port", 12, 19, Deck::kSub, 0}};
    start.later_plans = {{"hard_plan_crate", "berth", 12, 18, Deck::kSub, 0},
                         {"hard_plan_crate", "vendor", 12, 18, Deck::kSub, 0}};
    World world(made_up_game(), 1, start);
    check(!world.can_place({"vendor", 5, 5, Deck::kSub, 0}), "a crate is in the way");
    check(!world.can_place({"vendor", 5, 5, Deck::kMid, 0}), "a deck the mission keeps shut");
    check(!world.unpack(0, 5, 5, Deck::kSub, 0), "nothing in the buffer yet");

    check(world.beam_in(0) && world.beam_in(0) && world.portables.empty() && world.buffer.size() == 2, "beamed in");
    check(!world.unpack(0, 5, 5, Deck::kSub, 0), "a scuzzer crate holds no room");
    check(!world.put_down(0, Deck::kSub, 2, 13) && !world.put_down(0, Deck::kSub, 0, 0) &&
              !world.put_down(0, Deck::kSub, 16, 5),
          "not on a room, a lift or outside the segment");
    check(world.put_down(0, Deck::kSub, 6, 6) && world.buffer.size() == 1, "put down");
    check(!world.free_cell(Deck::kSub, 6, 6), "one crate a cell");

    check(!world.unpack(0, 4, 4, Deck::kSub, 0), "over the crate that was put down");
    check(world.unpack(0, 8, 4, Deck::kSub, 0), "the port");
    check(world.count("port") == 1 && world.buffer.empty() && world.energy.stored == 1000, "built at no cost");
    check(world.portables.size() == 2 && world.portables.back().content == "berth", "the next plan crate, the berth");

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

RE_TEST(world_berth_with_five_bunks) {
    MissionStart start = two_rooms(5000);
    start.portables = {{"hard_plan_crate", "berth", 6, 6, Deck::kSub, 0}};
    start.later_plans = {{"hard_plan_crate", "lavotron", 12, 18, Deck::kSub, 0}};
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
    check(world.price(plan.fittings) == 2400, "four bunks and the door");
    check(world.build(0, plan) && world.energy.stored == 2600 && world.buffer.empty(), "built");
    check(world.count("berth") == 1 && world.fitted("bunk") == 4 && world.room_at(Deck::kSub, 5, 25), "it stands");
    check(world.portables.empty(), "the script waits for a fifth bunk");

    std::vector<Fitting> more = plan.fittings;
    more.push_back({"bunk", 5, 21, 0});
    check(world.refit(2, more) && world.energy.stored == 2100 && world.fitted("bunk") == 5, "the fifth bunk");
    check(world.portables.size() == 1 && world.portables[0].content == "lavotron", "the next plan");
    more.pop_back();
    check(world.refit(2, more) && world.energy.stored == 2225, "recycled");
    check(!world.refit(2, {door}) && !world.refit(0, more), "not without a bunk, and no fixed room");
    world.energy.stored = 499;
    more.push_back({"bunk", 5, 21, 0});
    check(!world.refit(2, more) && world.energy.stored == 499 && world.fitted("bunk") == 4, "too dear");
}
