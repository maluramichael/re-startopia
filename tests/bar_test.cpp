// The Rough, Cocktail and Beer Bar and the Slugpartment: bought, set down, furnished and used by guests who drink at
// the counter and at a table (docs/mechanik.md, "Bars").
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include <re/test.h>

#include "gfx/layout.h"
#include "platform/files.h"
#include "shots.h"
#include "station_play.h"
#include "world/mission_run.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

struct Sold {
    const char* type;
    int room, counter, table;  // what the class data asks for the plans, the counter and the table
    const char* guest;
};
constexpr Sold kBars[] = {{"rough_bar", 6000, 1000, 500, "salt_hog"},
                          {"cocktail_bar", 10000, 2000, 1000, "grey"},
                          {"beer_bar", 8000, 1500, 750, "salt_hog"},
                          {"slugpartment", 20000, 3000, 1000, "gem_slug"}};

// A bar of ten by eight with its counter in the west and a table in the east, where there is room for one.
RoomPlacement planned(const World& world, const std::string& type) {
    const Span span = world.span(Deck::kMid);
    const std::vector<std::string> pieces = room_furniture(type);
    for (int y = 2; y < 20; ++y)
        for (int x = span.first_cell() + 1; x < span.end_cell() - 1; ++x) {
            RoomPlacement room{type, x, y, Deck::kMid, 0};
            room.along = 10, room.across = 8;
            if (!world.can_place(room)) continue;
            room.fittings = {{"door", x + 4, y + 7, 2},
                             {pieces[0], x + 3, y + 4, 0},
                             {pieces[1], x + 8, y + 3, 0},
                             {"clock", x + 8, y, 0}};
            return room;
        }
    check(false, "somewhere the bar fits");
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

bool drinking(World& world, int number) {
    const Peep* p = world.peep(number);
    return p && p->job == Peep::Job::kUse && world.seated(*p);
}

bool at_table(World& world, int number) {
    if (!drinking(world, number)) return false;
    const Peep& p = *world.peep(number);
    return bar_table(world.rooms()[static_cast<size_t>(p.target)].at.fittings[static_cast<size_t>(p.place)].type);
}

// A picture of the bar, into the folder STARTOPIA_SHOTS names, as the game shows the saved station.
void shot(StationPlay& play, const std::string& game_dir, const RoomPlacement& room, const std::string& name,
          int rounds = 0) {
    if (!shots_folder()) return;
    const auto copy = StationPlay::load(game_dir + "/app", play.save());
    copy->set_layout(make_layout(640, 480, 0, true, false));
    copy->deck = Deck::kMid;
    step_until(copy->world, rounds, [] { return false; });  // the droid is not saved: it starts anew
    copy->camera.position = {(room.x + 1) * 256.0f, (room.y + 3) * 256.0f + 1500, -1700};
    copy->camera.yaw = 1792, copy->camera.pitch = 300;
    Image picture(kSceneWidth, kSceneHeight);
    draw_scene(copy->view(copy->world.round() / double{World::kRoundsPerSecond} + 0.1, false).triangles, picture);
    keep_shot(name, picture);
}

}  // namespace

RE_TEST_DATA(bars_are_bought_built_and_serve_their_guests) {
    for (const Sold& bar : kBars) {
        const std::string type = bar.type;
        StationPlay play(game_dir + "/app", 7, false, "English", 3u);
        World& world = play.world;
        world.lock(Deck::kMid, false);
        world.lock(Deck::kBio, true);  // more fun than any bar
        world.energy.stored = 200000;
        const RoomPlacement plan = planned(world, type);
        check(world.list_price("hard_plan_crate", type) == bar.room, "the plans of the " + type);
        check(world.list_price("furniture_plan_crate", plan.fittings[1].type) == bar.counter, "its counter");
        check(world.list_price("furniture_plan_crate", plan.fittings[2].type) == bar.table, "and table");
        check(play.script.read(world, type + "_count") == 0, "none yet");
        world.discover("@" + tech_name(type));
        const auto sold = world.products();
        check(std::any_of(sold.begin(), sold.end(), [&](const Product& p) { return p.content == type; }),
              "the factory makes crates of it once it is known");

        RoomPlacement narrow = plan;
        narrow.along = room_least(type) - 1;
        check(!world.can_place(narrow), "never under its least length");
        add_scuzzers(world);
        world.buffer.push_back({"hard_plan_crate", type, 0, 0, Deck::kSub, 0});
        check(world.build(world.buffer.size() - 1, plan), "the " + type + " is set down and furnished");
        const size_t index = world.rooms().size() - 1;
        check(step_until(world, 6000, [&] { return world.rooms()[index].built(); }), "the scuzzers build it");
        check(play.script.read(world, type + "_count") == 1, "the scripts count it");

        const int guest = add_guest(world, bar.guest);
        check(step_until(world, 3000, [&] { return drinking(world, guest); }),
              std::string("a bored ") + bar.guest + " takes a seat");
        const int money = world.peep(guest)->money;
        const int fun = world.peep(guest)->needs[kFun], food = world.peep(guest)->needs[kNourishment];
        step_until(world, 60, [] { return false; });
        check(drinking(world, guest), "it stays");
        check(world.peep(guest)->needs[kFun] > fun, "it is fun");
        check(world.peep(guest)->needs[kNourishment] < food, "but no meal");
        check(world.peep(guest)->money == money, "it pays when it goes");

        for (const char* race : {"grey", "gor", "zedem_monk", "siren", "targ", "karmarama"}) add_guest(world, race);
        step_until(world, 400, [] { return false; });
        {
            const auto copy = StationPlay::load(game_dir + "/app", play.save());
            check(copy->script.read(copy->world, type + "_count") == 1, "a saved game keeps the bar");
            const Peep *was = world.peep(guest), *is = copy->world.peep(guest);
            check(is && is->job == was->job && is->place == was->place && is->charge == was->charge &&
                      is->act == was->act && is->spot == was->spot,
                  "and the guest on its seat");
        }
        shot(play, game_dir, plan, type);

        world.peep(guest)->needs[kSleep] = 100;
        check(step_until(world, 300, [&] { return world.peep(guest)->job != Peep::Job::kUse; }),
              "tired, it leaves the bar");
        check(world.peep(guest)->money < money, "and has paid");
    }
}

RE_TEST_DATA(a_drunk_sleeps_it_off_at_the_table) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    const RoomPlacement room = planned(world, "beer_bar");
    world.add_room(room, room_footprint(room));
    const int guest = add_guest(world, "salt_hog");
    check(step_until(world, 6000, [&] { return at_table(world, guest); }), "sooner or later it sits at the table");
    // Enough to drink, nothing to go home for.
    world.peep(guest)->needs.fill(kNeedMost);
    world.peep(guest)->needs[kDrunkness] = 2000;
    check(step_until(world, 100, [&] { return world.peep(guest)->act == Peep::kBarAsleep; }), "it passes out");
    shot(play, game_dir, room, "drunk");
    check(step_until(world, 3000,
                     [&] {
                         world.peep(guest)->needs[kSleep] = world.peep(guest)->needs[kNourishment] =
                             world.peep(guest)->needs[kToilet] = kNeedMost;
                         return world.peep(guest)->act != Peep::kBarAsleep;
                     }),
          "and wakes up");
    check(world.peep(guest)->needs[kDrunkness] < 500, "once it has slept it off");
}

// The class data gives 2 of the mind a second in a sound bar and takes 5 in a faulty one; the Slugpartment gives 10.
RE_TEST_DATA(a_faulty_bar_spoils_the_mood) {
    struct Case {
        const char *type, *guest;
        int drop;
    };
    for (const Case& c : {Case{"beer_bar", "salt_hog", 7}, Case{"slugpartment", "gem_slug", 15}}) {
        StationPlay play(game_dir + "/app", 7, false, "English", 3u);
        World& world = play.world;
        world.lock(Deck::kMid, false);
        const RoomPlacement plan = planned(world, c.type);
        world.add_room(plan, room_footprint(plan));
        const size_t index = world.rooms().size() - 1;
        const int guest = add_guest(world, c.guest);
        int sound = 0;
        for (const bool faulty : {false, true}) {
            while (faulty && world.rooms()[index].wear < 60000) world.use(index);
            const auto content = [&] {
                Peep& p = *world.peep(guest);
                p.needs.fill(kNeedMost), p.needs[kFun] = 100, p.needs[kDrunkness] = 0;
                return drinking(world, guest) && world.rooms()[index].faulty == faulty;
            };
            check(step_until(world, 6000, content),
                  std::string("it drinks in a ") + (faulty ? "faulty " : "sound ") + c.type);
            world.peep(guest)->needs[kMind] = 5000;
            step_until(world, World::kRoundsPerSecond, [] { return false; });
            const int mind = world.peep(guest)->needs[kMind];
            if (faulty) check(mind == sound - c.drop, "the mind goes to " + std::to_string(mind));
            sound = mind;
        }
    }
}

// A meal from a faulty dine-o-mat does what one from a sound machine does and MOOD_INC_FOOD_POISONING on top.
RE_TEST_DATA(a_faulty_dine_o_mat_poisons) {
    const ClassData data = load_class_data(game_dir + "/app", 7);
    const std::vector<int>& poison = data.mood("MOOD_INC_FOOD_POISONING", "salt_hog");
    check(std::any_of(poison.begin(), poison.end(), [](int v) { return v != 0; }), "the row does something");

    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    const int x = world.span(Deck::kSub).first_cell();
    RoomPlacement plan{"vendor", x, 0, Deck::kSub, 0};
    for (int cell = 0; cell < 20 * 40 && !world.can_place(plan); ++cell) plan.x = x + cell % 20, plan.y = cell / 20;
    check(world.can_place(plan), "somewhere the dine-o-mat fits");
    world.add_room(plan, room_footprint(plan));
    const size_t index = world.rooms().size() - 1;
    const int guest = add_guest(world, "salt_hog");

    std::array<int, kNeeds> sound{};
    for (const bool faulty : {false, true}) {
        while (faulty && world.rooms()[index].wear < 60000) world.use(index);
        bool served = false;
        for (int i = 0; i < 20000 && !served; ++i) {
            Peep& p = *world.peep(guest);
            const Room& machine = world.rooms()[index];
            const bool there = p.job == Peep::Job::kUse && p.target == static_cast<int>(index);
            p.needs.fill(there ? kNeedMost / 2 : kNeedMost), p.money = 1000;
            p.needs[kNourishment] = 100;
            if (!there) p.needs[kDrunkness] = 0;
            const bool as_wanted = there && machine.faulty == faulty;
            const int left = machine.food[World::kEnergyFood];
            world.energy.stored = 100000, world.step();
            // Not in the round in which the needs of everybody go down.
            served = as_wanted && machine.food[World::kEnergyFood] < left && world.round() % World::kRoundsPerSecond;
        }
        check(served, faulty ? "a faulty meal" : "a sound meal");
        const auto& needs = world.peep(guest)->needs;
        if (!faulty) sound = needs;
        for (size_t i = 0; faulty && i < needs.size(); ++i)
            check(needs[i] == std::min(kNeedMost, sound[i] + poison.at(i)), "need " + std::to_string(i));
    }
}

// The red and the blue light that what rises over the counters adds to a picture.
std::array<float, 2> counter_light(StationPlay& play, const std::vector<CounterSteam>& counters) {
    std::array<float, 2> light{};
    for (const bool shown : {true, false}) {
        play.scene.steam(shown ? counters : std::vector<CounterSteam>{}, 1000);
        for (const Triangle& t : play.scene.view(play.camera, 1, true, {}, {}))
            for (const RasterVertex& v : t.v)
                light[0] += shown ? v.light[0] : -v.light[0], light[1] += shown ? v.light[2] : -v.light[2];
    }
    return light;
}

RE_TEST_DATA(a_faulty_bar_sparks_in_place_of_the_steam) {
    for (const std::string type : {"rough_bar", "beer_bar"}) {
        StationPlay play(game_dir + "/app", 7, false, "English", 3u);
        World& world = play.world;
        world.lock(Deck::kMid, false);
        world.lock(Deck::kBio, true);  // more fun than any bar
        world.energy.stored = 200000;
        const RoomPlacement plan = planned(world, type);
        world.add_room(plan, room_footprint(plan));
        const size_t index = world.rooms().size() - 1;
        play.deck = Deck::kMid;
        play.camera.position = {(plan.x + 5) * 256.0f, (plan.y + 4) * 256.0f + 1500, -1700};
        play.camera.yaw = 0, play.camera.pitch = 300;
        check(step_until(world, 200, [&] { return world.rooms()[index].working(); }), "the " + type + " works");
        play.view(world.round() / double{World::kRoundsPerSecond}, false);

        const std::vector<CounterSteam> sound = counter_steams(world, Deck::kMid);
        check(sound.size() == 1 && !sound[0].faulty, "steam while it is sound");
        const std::array<float, 2> grey = counter_light(play, sound);
        check(grey[0] > 0 && std::abs(grey[0] - grey[1]) < 0.01f * grey[0], "the steam is grey");

        while (world.rooms()[index].wear < 60000) world.use(index);
        check(step_until(world, 6000, [&] { return world.rooms()[index].faulty; }), "worn, it is faulty");
        const std::vector<CounterSteam> worn = counter_steams(world, Deck::kMid);
        check(worn.size() == 1 && worn[0].faulty, "sparks in its place");
        const std::array<float, 2> fire = counter_light(play, worn);
        check(fire[1] > 0 && fire[0] > 2 * fire[1], "they glow red");
        shot(play, game_dir, plan, type + "_faulty", 40);
    }
}

RE_TEST_DATA(the_pianist_plays_and_the_counters_steam_while_the_bar_works) {
    for (const std::string type : {"cocktail_bar", "rough_bar", "beer_bar"}) {
        StationPlay play(game_dir + "/app", 7, false, "English", 3u);
        World& world = play.world;
        world.lock(Deck::kMid, false);
        world.lock(Deck::kBio, true);  // more fun than any bar
        world.energy.stored = 200000;
        const RoomPlacement plan = planned(world, type);
        world.add_room(plan, room_footprint(plan));
        const size_t index = world.rooms().size() - 1;
        const auto droid = [&]() -> std::string {
            for (const Figure& f : figures(world, 0, Deck::kMid))
                if (f.model == Figure::kPianist) return f.take;
            return "";
        };
        const bool cocktail = type == "cocktail_bar";
        play.deck = Deck::kMid;
        play.camera.position = {(plan.x + 5) * 256.0f, (plan.y + 4) * 256.0f + 1500, -1700};
        play.camera.yaw = 0, play.camera.pitch = 300;
        check(step_until(world, 200, [&] { return world.rooms()[index].working(); }), "the " + type + " works");
        check(counter_steams(world, Deck::kMid).size() == (cocktail ? 0u : 1u), "steam over its counter");
        if (cocktail) {
            world.step();
            check(droid() == "turnon", "the droid starts up");
            step_until(world, 12, [] { return false; });
            check(droid() == "play", "and plays");
            const Pianist before = pianist(world.rooms()[index], 0);
            step_until(world, 250, [] { return false; });
            const Pianist after = pianist(world.rooms()[index], 0);
            check(before.at != after.at, "flying about");
            check(after.at[0] >= plan.x && after.at[0] <= plan.x + plan.along && after.at[1] >= plan.y &&
                      after.at[1] <= plan.y + plan.across,
                  "inside its room");
        } else {
            check(droid().empty(), "no droid in the " + type);
        }
        check(play.room_loop(type).volume > 0.5f, "its loop sounds");
        check(read_file(game_dir + "/app/data/sfx/hi/sfx/facilities/" +
                        (cocktail              ? "Cocktail Bar"
                         : type == "rough_bar" ? "Rough Bar"
                                               : "beer bar") +
                        "/Loop.TFA")
                      .size() > 0,
              "from a file the game has");
        shot(play, game_dir, plan, type + "_alive", type == "cocktail_bar" ? 250 : 150);

        check(world.switch_room(index), "switched off");
        check(step_until(world, 100, [&] { return !world.rooms()[index].working(); }), "it stops working");
        check(counter_steams(world, Deck::kMid).empty(), "no steam");
        check(play.room_loop(type).volume == 0, "and no sound");
        if (cocktail) {
            check(droid() == "turnoff", "the droid shuts down");
            const Pianist rest = pianist(world.rooms()[index], 0);
            step_until(world, 30, [] { return false; });
            check(droid() == "off" && pianist(world.rooms()[index], 0).at == rest.at, "and rests where it was");
        }
    }
}

// The class data gives a gem slug 10 of the mind and 150 of the fun a second there, and every other race nothing.
RE_TEST_DATA(a_slugpartment_is_for_gem_slugs_only) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    const RoomPlacement plan = planned(world, "slugpartment");
    world.add_room(plan, room_footprint(plan));
    const size_t index = world.rooms().size() - 1;
    check(fitting_cells({"slug_bar_bar", 0, 0, 0}).size() == 5, "the counter is a cross");
    check(fitting_cells({"slug_bar_table", 0, 0, 0}).size() == 9, "the pod three by three");
    std::vector<int> slugs, others;
    for (const char* race : {"salt_hog", "grey", "gor", "zedem_monk", "siren", "targ", "karmarama", "turakken"})
        others.push_back(add_guest(world, race));
    for (int i = 0; i < 7; ++i) slugs.push_back(add_guest(world, "gem_slug"));

    // Four at the counter, one in the pod, and two find no seat.
    int most = 0;
    bool strangers = false, pod = false, talks = false;
    std::set<std::array<int, 2>> corners;
    for (int round = 0; round < 3000; ++round) {
        for (const int number : slugs) {
            Peep& p = *world.peep(number);
            p.needs.fill(kNeedMost), p.needs[kFun] = 100, p.needs[kDrunkness] = 0;
        }
        world.step();
        std::set<std::array<int, 2>> seats;
        int inside = 0;
        for (const int number : slugs) {
            if (!drinking(world, number)) continue;
            const Peep& p = *world.peep(number);
            const std::array<float, 2> at = world.inside(p);
            seats.insert({p.place, p.charge}), ++inside;
            const Fitting& piece = plan.fittings[static_cast<size_t>(p.place)];
            const float dx = at[0] - static_cast<float>(piece.x) - 0.5f,
                        dy = at[1] - static_cast<float>(piece.y) - 0.5f;
            if (piece.type == "slug_bar_table") {
                pod = true, talks = talks || p.act == Peep::kBarTalks;
                check(dx == 0 && dy == 0, "in the middle of the pod");
            } else {
                check(std::abs(dx) == 1 && std::abs(dy) == 1, "at a corner of the counter");
                corners.insert({static_cast<int>(dx), static_cast<int>(dy)});
            }
        }
        check(static_cast<int>(seats.size()) == inside, "one slug to a seat");
        most = std::max(most, inside);
        for (const int number : others) {
            const Peep* p = world.peep(number);
            strangers = strangers || (p && p->target == static_cast<int>(index) &&
                                      (p->job == Peep::Job::kGo || p->job == Peep::Job::kUse));
        }
    }
    check(most == 5, "five have a seat, not " + std::to_string(most));
    check(corners.size() == 4, "all four corners of the counter are used");
    check(pod && !talks, "who lies in the pod has nobody to talk to");
    check(!strangers, "no other race goes there");
    shot(play, game_dir, plan, "slugpartment_full");

    bool lies = false;
    for (const Figure& f : figures(world, 0, Deck::kMid)) {
        if (f.model != Figure::kGemSlug) continue;
        const float x = f.position.x / 256 - static_cast<float>(plan.fittings[2].x) - 0.5f;
        const float y = f.position.y / 256 - static_cast<float>(plan.fittings[2].y) - 0.5f;
        lies = lies || (x == 0 && y == 0 && f.heading == 0);
    }
    check(lies, "it looks out of the pod's front");
    check(counter_steams(world, Deck::kMid).empty(), "no steam over this counter");
}
