// What a peep with nothing to do goes to (docs/engine/simulation.md, "What a peep does next").
#include <string>

#include <re/test.h>

#include "world/mission.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

constexpr int kMission = 5;

// Steps off in a corridor with nothing but that need. Returns its number.
int visitor(World& world, Need need, int value) {
    Guest who;
    who.race = "salt_hog";
    who.needs.fill(kNeedMost);
    who.needs[need] = value, who.needs[kDrunkness] = 0;
    who.at = {{world.span(Deck::kSub).first_cell() + 6, 15}};
    world.add_peep(who);
    return world.peeps().back().number;
}

// The room it sets off for within a few seconds, -1: none.
int goal_of(World& world, int number) {
    for (int round = 0; round < 200; ++round) {
        world.energy.stored = 100000;
        world.step();
        const Peep* const p = world.peep(number);
        if (p && p->job == Peep::Job::kGo) return p->target;
    }
    return -1;
}

int add(World& world, const std::string& type, int x, int y) {
    const RoomPlacement at{type, world.span(Deck::kSub).first_cell() + x, y, Deck::kSub, 0};
    check(world.can_place(at), type + " fits");
    world.add_room(at, room_footprint(at));
    return static_cast<int>(world.rooms().size()) - 1;
}

}  // namespace

// The weights of two rooms far off for a small need are below what is drawn: each gets some of the visitors.
RE_TEST_DATA(choice_is_drawn_between_rooms_alike) {
    const std::string dir = game_dir + "/app";
    World world(dir, kMission, load_mission(dir, kMission));
    const int one = add(world, "lavotron", 6, 24), other = add(world, "lavotron", 6, 4);
    int there = 0, yonder = 0;
    for (int i = 0; i < 20; ++i) {
        const int number = visitor(world, kToilet, 6400);
        const int goal = goal_of(world, number);
        there += goal == one, yonder += goal == other;
        // Until both are free again.
        for (int round = 0; round < 600 && world.peep(number)->job != Peep::Job::kIdle; ++round) world.step();
    }
    check(there > 4 && yonder > 4, std::to_string(there) + " to one, " + std::to_string(yonder) + " to the other");
}

// What a visit does for the needs has to be worth the way: nobody goes for a need that is nearly met.
RE_TEST_DATA(choice_leaves_a_small_need_alone) {
    const std::string dir = game_dir + "/app";
    World world(dir, kMission, load_mission(dir, kMission));
    const int room = add(world, "lavotron", 9, 15);
    check(goal_of(world, visitor(world, kToilet, 8000)) == -1, "a fifth is missing: it stays");
    check(goal_of(world, visitor(world, kToilet, 5000)) == room, "half is missing: it goes");
}
