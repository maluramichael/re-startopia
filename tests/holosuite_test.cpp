// The HoloSuite: bought, set down and visited, with its door, its show and what it costs (docs/mechanik.md,
// "HoloSuite").
#include <algorithm>
#include <filesystem>
#include <string>

#include <re/test.h>

#include "mid_deck_room.h"
#include "world/mission_run.h"

using namespace startopia;
using re::test::check;

namespace {

// A station with a finished HoloSuite and nobody in it.
struct Suite : MidDeckRoom {
    explicit Suite(const std::string& game_dir) : MidDeckRoom(game_dir, "holosuite") {
        // From the corner beside the door, so that both the door and what is behind the windows show.
        look(256, 210, 200, 1900);
    }
    const HoloShow& show() const { return room().holo; }
    bool reaches(HoloShow::State state, int rounds) {
        return step_until(world, rounds, [&] { return show().state == state; });
    }
};

}  // namespace

RE_TEST_DATA(a_holosuite_is_bought_built_and_visited) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    check(world.list_price("hard_plan_crate", "holosuite") == 15000, "the plans of the HoloSuite");
    check(play.script.read(world, "holosuite_count") == 0, "none yet");
    world.discover("@suites");
    const auto sold = world.products();
    check(std::any_of(sold.begin(), sold.end(), [](const Product& p) { return p.content == "holosuite"; }),
          "the factory makes crates of it once it is known");
    const RoomPlacement plan = planned(world, "holosuite");
    add_scuzzers(world);
    world.buffer.push_back({"hard_plan_crate", "holosuite", 0, 0, Deck::kSub, 0});
    check(world.unpack(world.buffer.size() - 1, plan.x, plan.y, plan.deck, plan.quarter_turns), "it is set down");
    const size_t index = world.rooms().size() - 1;
    check(step_until(world, 6000, [&] { return world.rooms()[index].built(); }), "the scuzzers build it");
    check(play.script.read(world, "holosuite_count") == 1, "the scripts count it");

    const int guest = add_guest(world, "salt_hog");
    const HoloShow& show = world.rooms()[index].holo;
    check(step_until(world, 3000, [&] { return show.state == HoloShow::kRuns; }), "a bored salt hog gets its show");
    check(world.peep(guest)->job == Peep::Job::kUse && world.peep(guest)->target == static_cast<int>(index),
          "it is the one inside");
    check(play.script.read(world, "holosuite_count") == 1, "still one");
}

RE_TEST_DATA(a_visit_to_the_holosuite_from_door_to_door) {
    Suite suite(game_dir);
    World& world = suite.world;
    const HoloShow& show = suite.show();
    const int number = add_guest(world, "gor");
    check(suite.reaches(HoloShow::kOpens, 3000), "the guest has the door opened");
    check(suite.reaches(HoloShow::kStarts, 40), "and is in before it shuts");
    check(!hidden(world, *world.peep(number)), "seen through the open door");
    shot(game_dir, suite.play, "holosuite_0_enters");
    check(step_until(world, 5, [&] { return show.shut(); }), "the door shuts");
    check(hidden(world, *world.peep(number)), "nobody sees it as it is any more");
    step_until(world, 25, [] { return false; });
    shot(game_dir, suite.play, "holosuite_1_starts");
    const int second = add_guest(world, "grey");
    check(suite.reaches(HoloShow::kRuns, 100), "the show");
    check(!suite.play.film().file.empty(), "it is heard");
    check(std::filesystem::exists(game_dir + "/app/data/sfx/" + suite.play.film().file), "its film is there");
    int screens = 0;
    for (int i = 0; i < 40; ++i) {
        world.step();
        screens += static_cast<int>(
            std::count_if(show.screens.begin(), show.screens.end(), [](const HoloScreen& s) { return s.life > 0; }));
        if (i == 25) shot(game_dir, suite.play, "holosuite_2_runs");
    }
    check(screens > 40, "screens float around it");
    {
        const auto copy = StationPlay::load(game_dir + "/app", suite.play.save());
        const HoloShow& kept = copy->world.rooms()[suite.index].holo;
        check(copy->script.read(copy->world, "holosuite_count") == 1, "a saved game keeps the HoloSuite");
        check(kept.state == show.state && kept.timer == show.timer && kept.film == show.film &&
                  kept.screens[0].angle == show.screens[0].angle && kept.dice.state == show.dice.state,
              "with its show");
        const Peep *was = world.peep(number), *is = copy->world.peep(number);
        check(is && is->job == was->job && is->busy == was->busy && is->target == was->target, "and its guest");
    }
    const int money = world.peep(number)->money, fun = world.peep(number)->needs[kFun];
    check(suite.reaches(HoloShow::kEnds, 100), "it ends");
    check(!hidden(world, *world.peep(number)) || show.shut(), "the guest shows again as the door opens");
    check(world.peep(number)->money == money, "it pays when it goes");
    step_until(world, 7, [] { return false; });
    shot(game_dir, suite.play, "holosuite_3_ends");
    check(suite.reaches(HoloShow::kShuts, 60), "it goes");
    check(world.peep(number)->money < money, "and has paid");
    check(world.peep(number)->needs[kFun] > fun, "it was fun");
    check(step_until(world, 1500,
                     [&] {
                         const Peep* p = world.peep(second);
                         return p && p->job == Peep::Job::kUse && p->target == static_cast<int>(suite.index) &&
                                show.state == HoloShow::kRuns;
                     }),
          "then it is the next one's turn");
}

RE_TEST_DATA(a_holosuite_without_power_lets_its_guest_go_for_nothing) {
    Suite suite(game_dir);
    World& world = suite.world;
    const int number = add_guest(world, "salt_hog");
    check(suite.reaches(HoloShow::kRuns, 3000), "the show runs");
    const int money = world.peep(number)->money;
    check(world.switch_room(suite.index), "switched off");
    check(suite.reaches(HoloShow::kBreaksOff, 60), "it breaks off");
    check(step_until(world, 40, [&] { return world.peep(number)->job != Peep::Job::kUse; }), "the guest goes");
    check(world.peep(number)->money == money, "without paying");
    check(suite.play.film().file.empty(), "silence");
    check(world.switch_room(suite.index), "switched on again");
    check(step_until(world, 200, [&] { return suite.show().shut() && suite.room().working(); }),
          "ready for the next one");
}
