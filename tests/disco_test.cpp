// The disco: bought, set down and danced in, with its DJ, its lights and its beat (docs/mechanik.md, "Disco").
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"
#include "gfx/layout.h"
#include "station_play.h"
#include "world/mission_run.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

// A disco of eight by eight with its door in the near wall.
RoomPlacement planned(const World& world) {
    const Span span = world.span(Deck::kMid);
    for (int y = 4; y < 20; ++y)
        for (int x = span.first_cell() + 1; x < span.end_cell() - 1; ++x) {
            RoomPlacement room{"disco", x, y, Deck::kMid, 0};
            room.along = 8, room.across = 8;
            if (!world.can_place(room)) continue;
            room.fittings = {{"door", x + 3, y + 7, 2}};
            return room;
        }
    check(false, "somewhere the disco fits");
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

bool on_the_floor(World& world, int number) {
    const Peep* p = world.peep(number);
    return p && p->job == Peep::Job::kUse && world.dancing(*p);
}

// Pictures into the folder STARTOPIA_SHOTS names, as the game shows the saved station: ten within a second.
void shots(StationPlay& play, const std::string& game_dir, const RoomPlacement& room) {
    const char* folder = std::getenv("STARTOPIA_SHOTS");
    if (!folder) return;
    const auto copy = StationPlay::load(game_dir + "/app", play.save());
    copy->set_layout(make_layout(640, 480, 0, true, false));
    copy->deck = Deck::kMid;
    copy->camera.position = {(room.x + 0.5f) * 256.0f, (room.y + 3) * 256.0f + 1500, -1900};
    copy->camera.yaw = 1792, copy->camera.pitch = 330;
    for (int frame = 0; frame < 10; ++frame) {
        const double seconds = (copy->world.round() + frame * 0.6) / World::kRoundsPerSecond;
        if (frame == 5) copy->world.step();
        Image picture(kSceneWidth, kSceneHeight);
        draw_scene(copy->view(seconds + 0.001, false).triangles, picture);
        check(write_bmp(std::string(folder) + "/disco_" + std::to_string(frame) + ".bmp", picture),
              "write the picture");
    }
}

}  // namespace

RE_TEST_DATA(a_disco_is_bought_built_and_danced_in) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    check(world.list_price("hard_plan_crate", "disco") == 10000, "the plans of the disco");
    check(play.script.read(world, "disco_count") == 0, "none yet");
    world.discover("@disco");
    const auto sold = world.products();
    check(std::any_of(sold.begin(), sold.end(), [](const Product& p) { return p.content == "disco"; }),
          "the factory makes crates of it once it is known");

    const RoomPlacement plan = planned(world);
    RoomPlacement narrow = plan;
    narrow.along = 3;
    check(!world.can_place(narrow), "never under four cells a side");
    add_scuzzers(world);
    world.buffer.push_back({"hard_plan_crate", "disco", 0, 0, Deck::kSub, 0});
    check(world.build(world.buffer.size() - 1, plan), "it is set down with nothing but its door");
    const size_t index = world.rooms().size() - 1;
    check(step_until(world, 6000, [&] { return world.rooms()[index].built(); }), "the scuzzers build it");
    check(play.script.read(world, "disco_count") == 1, "the scripts count it");

    const int guest = add_guest(world, "salt_hog");
    check(step_until(world, 3000, [&] { return on_the_floor(world, guest); }), "a bored salt hog dances");
    const int money = world.peep(guest)->money, fun = world.peep(guest)->needs[kFun];
    const DiscoShow before = world.rooms()[index].disco;
    step_until(world, 60, [] { return false; });
    check(on_the_floor(world, guest), "it goes on");
    check(world.peep(guest)->needs[kFun] > fun, "it is fun");
    check(world.peep(guest)->money == money, "it pays when it goes");
    const DiscoShow& now = world.rooms()[index].disco;
    for (size_t i = 0; i < now.bots.size(); ++i) {
        const DiscoBot& bot = now.bots[i];
        check(bot.at != before.bots[i].at, "DJ and lights fly");
        check(bot.at[0] > plan.x * 256 && bot.at[0] < (plan.x + 8) * 256 && bot.at[1] > plan.y * 256 &&
                  bot.at[1] < (plan.y + 8) * 256,
              "and stay in the room");
    }
    check(now.track != before.track && now.tempo > 0, "the record runs");

    for (const char* race : {"grey", "gor", "zedem_monk", "siren", "targ", "karmarama", "turakken"})
        add_guest(world, race);
    check(step_until(world, 600,
                     [&] {
                         return std::count_if(world.peeps().begin(), world.peeps().end(), [&](const Peep& p) {
                                    return p.job == Peep::Job::kUse && world.dancing(p);
                                }) >= 6;
                     }),
          "they share the floor");
    {
        const auto copy = StationPlay::load(game_dir + "/app", play.save());
        check(copy->script.read(copy->world, "disco_count") == 1, "a saved game keeps the disco");
        const Peep *was = world.peep(guest), *is = copy->world.peep(guest);
        check(is && is->job == was->job && is->place == was->place && is->act == was->act && is->spot == was->spot,
              "and the dancer on its spot");
        const DiscoShow &then = world.rooms()[index].disco, &kept = copy->world.rooms()[index].disco;
        check(kept.beat == then.beat && kept.tempo == then.tempo && kept.bots[0].at == then.bots[0].at &&
                  kept.dice.state == then.dice.state,
              "with its record and its DJ");
    }
    shots(play, game_dir, plan);

    // A worn floor does less good (MOOD_INC_DANCING_DAMAGED): in the missions' rows it costs the mind.
    const auto mind_gained = [&] {
        world.peep(guest)->needs[kMind] = kNeedMost / 2;
        step_until(world, 30, [] { return false; });
        check(on_the_floor(world, guest), "it dances on");
        return world.peep(guest)->needs[kMind] - kNeedMost / 2;
    };
    const int sound = mind_gained();
    while (world.rooms()[index].wear < kWearMost / 2) world.use(index);
    check(mind_gained() < sound, "less on a damaged one");

    world.peep(guest)->needs[kFun] = kNeedMost;
    check(step_until(world, 300, [&] { return world.peep(guest)->job != Peep::Job::kUse; }),
          "once it has had its fun it goes");
    check(world.peep(guest)->money < money, "and has paid");
}
