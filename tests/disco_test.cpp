// The disco: bought, set down and danced in, with its DJ, its lights and its beat (docs/mechanik.md, "Disco").
#include <algorithm>
#include <cstdio>
#include <string>

#include <re/test.h>

#include "mid_deck_room.h"
#include "platform/mixer.h"
#include "station_sound.h"
#include "world/mission_run.h"
#include "world/station_disco.h"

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

bool on_the_floor(World& world, int number) {
    const Peep* p = world.peep(number);
    return p && p->job == Peep::Job::kUse && world.dancing(*p);
}

// Pictures into the folder STARTOPIA_SHOTS names, as the game shows the saved station: ten within a second.
void shots(StationPlay& play, const std::string& game_dir, const RoomPlacement& room) {
    if (!shots_folder()) return;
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
        keep_shot("disco_" + std::to_string(frame), picture);
    }
    // One of the lights from near.
    const Vec3 light = discos(copy->world, 0, Deck::kMid).at(0).at[2];
    copy->camera.position = {light.x, light.y + 600, light.z - 350};
    copy->camera.yaw = 0, copy->camera.pitch = 170;
    Image picture(kSceneWidth, kSceneHeight);
    draw_scene(copy->view(copy->world.round() / double{World::kRoundsPerSecond} + 0.001, false).triangles, picture);
    keep_shot("disco_light", picture);
}

}  // namespace

// A droid in the middle over a wide floor, looking to +y.
RE_TEST(disco_spots_colour_the_floor_and_turn_with_their_droid) {
    DiscoPose disco;
    disco.floor = {0, 0, 16, 16};
    disco.at.fill({2048, 2048, -817});
    const Vec3 up{0, 0, -1};
    // Each spot meets the floor at 64 as far beside the droid as it leans.
    const float reach = 881 / 0.81f;
    using Light = std::array<float, 3>;
    const auto at = [&](float x, float y) { return disco_light({2048 + x, 2048 + y, 64}, up, disco_spots(disco)); };
    const auto brighter = [](const Light& light, size_t channel) { return light[channel] > 0.6f; };
    const Light red = at(-reach, reach), green = at(reach, reach), blue = at(-reach, -reach),
                yellow = at(reach, -reach);
    check(brighter(red, 0) && red[1] == 0.4f && red[2] == 0.4f, "red");
    check(brighter(green, 1) && green[0] == 0.4f && green[2] == 0.4f, "green");
    check(brighter(blue, 2) && blue[0] == 0.4f && blue[1] == 0.4f, "blue");
    check(brighter(yellow, 0) && yellow[0] == yellow[1] && yellow[2] == 0.4f, "yellow");
    check(at(0, 0) == Light{0.4f, 0.4f, 0.4f}, "only the room's own light right below");
    check(disco_light({2048 + reach, 2048 + reach, 64}, {0, 0, 1}, disco_spots(disco)) == Light{0.4f, 0.4f, 0.4f},
          "and on what looks away");

    disco.heading.fill(512);
    const Light turned = at(-reach, -reach);
    check(brighter(turned, 0) && turned[2] == 0.4f, "a quarter turn on, red falls where blue was");
}

// The dots of the mirror ball fade with the room's power and lie only on what faces the first light.
RE_TEST(disco_dots_fade_with_the_power) {
    DiscoPose disco;
    disco.floor = {0, 0, 4, 4};
    disco.at.fill({512, 512, -717});
    const Image dots(1, 1);
    const auto floor = [](float way) {
        const Vec3 n{0, 0, way};
        return WorldTriangle{{{{0, 0, 64}, 0, 0, {1, 1, 1}, n},
                              {{1024, 0, 64}, 1, 0, {1, 1, 1}, n},
                              {{0, 1024, 64}, 0, 1, {1, 1, 1}, n}},
                             nullptr};
    };
    const auto added = [&](float power, float way) {
        disco.power = power;
        std::vector<WorldTriangle> list{floor(way)};
        sparkle(list, 0, disco, dots);
        return list.size() > 1 ? list[1].c[0].light[0] : 0;
    };
    const float full = added(1, -1);
    check(full > 0.5f && std::abs(added(0.5f, -1) - full / 2) < 1e-6f, "half the power, half as bright");
    check(added(0, -1) == 0 && added(4 / 255.0f, -1) == 0, "none without power");
    check(added(1, 1) == 0, "none on the far side");
    check(disco_around({disco}, {100, 100, 0}) && !disco_around({disco}, {1100, 100, 0}), "only in its cells");
}

RE_TEST_DATA(a_worn_disco_bends_its_loop) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    play.deck = Deck::kMid;
    world.lock(Deck::kMid, false);
    const RoomPlacement plan = planned(world);
    world.add_room(plan, room_footprint(plan));
    const size_t index = world.rooms().size() - 1;
    play.camera.position = {(plan.x + 4) * 256.0f, (plan.y + 4) * 256.0f + 1500, -1700};
    play.camera.yaw = 0, play.camera.pitch = 300;
    const auto step = [&] {
        world.energy.stored = 200000;
        world.step();
    };
    for (int i = 0; i < 20; ++i) step();
    check(world.rooms()[index].working() && play.room_loop("disco").volume > 0, "it is heard");
    check(play.room_loop("disco").pitch == 1, "a new one at its own speed");

    while (world.rooms()[index].wear < kWearMost / 2) world.use(index);
    float lowest = 1, highest = 1;
    bool same = true;
    for (int i = 0; i < 20000 && (lowest > 0.9f || highest < 1.1f); ++i) {
        step();
        const float pitch = world.rooms()[index].disco.pitch;
        same &= !world.rooms()[index].working() || play.room_loop("disco").pitch == pitch;
        lowest = std::min(lowest, pitch), highest = std::max(highest, pitch);
    }
    check(lowest <= 0.9f && highest >= 1.1f, "a worn one drags and races");
    check(same, "and its loop follows in every round");
    check(play.room_loop("beer_bar").pitch == 1, "no other room's does");

    recording_mixer() = std::make_unique<Mixer>();
    {
        Voice music;
        StationSound sound(game_dir + "/app", music, 1, true);
        const auto samples = load_sound(game_dir + "/app/data/sfx/hi/sfx/facilities/Disco/Loop.TFA").samples;
        for (int i = 0; i < 3; ++i) {
            sound.update(play, i / 6.0);
            const auto& tracks = recording_mixer()->tracks;
            const auto loop = std::find_if(tracks.begin(), tracks.end(),
                                           [&](const auto& track) { return track->audio.samples == samples; });
            const float pitch = world.rooms()[index].disco.pitch;
            check(loop != tracks.end() && (*loop)->loop && pitch != 1 && (*loop)->pitch == pitch,
                  "what plays runs at pitch " + std::to_string(pitch));
            step();
        }
    }
    recording_mixer() = nullptr;
}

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
