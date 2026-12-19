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

// A game folder with made-up class data for four rooms; mission 1 makes the node's energy dearer.
std::string made_up_game() {
    char temp[MAX_PATH];
    check(GetTempPathA(MAX_PATH, temp) > 0, "temp folder");
    const std::string dir = std::string(temp) + "startopia_world";
    for (const char* sub : {"", "/missions", "/missions/00", "/missions/01"}) CreateDirectoryA((dir + sub).c_str(), 0);
    write(dir + "/missions/00/Class Data In00.txt",
          "// comment\r\n[ROOM Collector]\r\nRunningCostPerMapSquare = -100\r\nCostToBuild = 50000\r\n"
          "[ROOM Collector Node]\r\nRunningCostPerMapSquare = -5000\r\n"
          "[ROOM Cargo Bay]\r\nRunningCostPerMapSquare = 100\r\n"
          "[FURN Bunk]\r\nCostToBuyFurniture = 500\r\n[DISEASE Cold]\r\nContagion = 5.000000\r\n");
    write(dir + "/missions/00/build changers in00.txt",
          "BUILD MODIFIER DATA\r\nBUILD SLONGS:\r\n"
          "COLLECTOR_NODE_SPEND          What a node takes: each time.          25\r\n"
          "COLLECTOR_NODE_STORE                                                 30\r\n");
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
