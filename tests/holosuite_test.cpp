// The HoloSuite: bought, set down and visited, with its door, its show and what it costs (docs/mechanik.md,
// "HoloSuite").
#include <algorithm>
#include <filesystem>
#include <string>

#include <re/test.h>

#include "gfx/layout.h"
#include "shots.h"
#include "station_play.h"
#include "world/mission_run.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

RoomPlacement planned(const World& world) {
    const Span span = world.span(Deck::kMid);
    for (int y = 6; y < 20; ++y)
        for (int x = span.first_cell() + 1; x < span.end_cell() - 1; ++x) {
            const RoomPlacement room{"holosuite", x, y, Deck::kMid, 0};
            if (world.can_place(room)) return room;
        }
    check(false, "somewhere the HoloSuite fits");
    return {};
}

void add_scuzzers(World& world) {
    const int x = world.span(Deck::kSub).first_cell() + 6;
    for (int i = 0; i < 4; ++i) {
        world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
        check(world.unpack(world.buffer.size() - 1, x + i, 16, Deck::kSub, 0), "a scuzzer");
    }
}

int add_guest(World& world, const char* race) {
    Guest who;
    who.race = race;
    who.needs.fill(kNeedMost);
    who.needs[kFun] = 100;
    who.needs[kDrunkness] = 0;
    who.at = {{world.span(Deck::kSub).first_cell() + 14, 20}};
    world.add_peep(who);
    return world.peeps().back().number;
}

template <class Done>
bool step_until(World& world, int rounds, Done done) {
    for (int i = 0; i < rounds && !done(); ++i)
        world.energy.stored = std::max(world.energy.stored, 100000), world.step();
    return done();
}

// A station with a finished HoloSuite and nobody in it.
struct Suite {
    StationPlay play;
    World& world;
    size_t index = 0;

    explicit Suite(const std::string& game_dir) : play(game_dir + "/app", 7, false, "English", 3u), world(play.world) {
        world.lock(Deck::kMid, false);
        world.energy.stored = 200000;
        const RoomPlacement plan = planned(world);
        world.add_room(plan, room_footprint(plan));
        index = world.rooms().size() - 1;
        play.deck = Deck::kMid;
        // From the corner beside the door, so that both the door and what is behind the windows show.
        play.camera.yaw = 256, play.camera.pitch = 210;
        const Vec3 ahead = play.camera.forward();
        play.camera.position = {(plan.x + 3) * 256.0f - ahead.x * 1900, (plan.y + 3) * 256.0f - ahead.y * 1900,
                                -200 - ahead.z * 1900};
    }
    const Room& room() const { return world.rooms()[index]; }
    const HoloShow& show() const { return room().holo; }
    bool reaches(HoloShow::State state, int rounds) {
        return step_until(world, rounds, [&] { return show().state == state; });
    }
};

// A picture into the folder STARTOPIA_SHOTS names.
void shot(const std::string& game_dir, StationPlay& play, const std::string& name) {
    if (!shots_folder()) return;
    const auto copy = StationPlay::load(game_dir + "/app", play.save());
    copy->set_layout(make_layout(640, 480, 0, true, false));
    copy->deck = Deck::kMid;
    copy->camera = play.camera;
    Image picture(kSceneWidth, kSceneHeight);
    draw_scene(copy->view((copy->world.round() + 0.5) / World::kRoundsPerSecond, false).triangles, picture);
    keep_shot(name, picture);
}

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
    const RoomPlacement plan = planned(world);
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
