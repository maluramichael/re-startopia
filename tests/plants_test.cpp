// The plants of the bio deck and the Karmaramas who plant them (docs/engine/biodeck.md, "Pflanzen und Ernte").
#include <algorithm>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <re/test.h>

#include "autopilot_parts.h"
#include "gfx/layout.h"
#include "shots.h"
#include "station_play.h"
#include "world/hand.h"
#include "world/land.h"
#include "world/mission.h"
#include "world/mission_run.h"
#include "world/projection.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

constexpr int kMission = 5;  // the one that asks for food

// The first cell a plant may stand on whose spot gives that type a rate the caller likes.
template <class Wanted>
std::optional<std::array<int, 2>> spot(const World& world, int type, Wanted wanted) {
    for (int x = world.span(Deck::kSub).first_cell(); x < world.span(Deck::kSub).end_cell(); x += 2)
        for (int y = 2; y <= 30; y += 2)
            if (world.plantable(x, y) && wanted(world.plant_growth(type, x, y))) return std::array<int, 2>{x, y};
    return std::nullopt;
}

struct Station {
    std::string dir;
    MissionStart start;
    World world;
    explicit Station(const std::string& game_dir)
        : dir(game_dir + "/app"), start(load_mission(dir, kMission)), world(dir, kMission, start) {
        world.lock(Deck::kBio, false);
    }
    void run(int rounds) {
        for (int i = 0; i < rounds; ++i) world.step();
    }
};

}  // namespace

// A plant grows on a spot of its climate and dies on one that is not.
RE_TEST_DATA(plants_grow_only_in_their_climate) {
    Station s(game_dir);
    World& world = s.world;
    int good = -1, bad = -1;
    for (int type = 0; type < 18 && (good < 0 || bad < 0); ++type) {
        const auto fits = spot(world, type, [](float rate) { return rate > 0; });
        const auto hurts = spot(world, type, [](float rate) { return rate < 0; });
        if (!fits || !hurts) continue;
        check(world.sow(type, (*fits)[0], (*fits)[1]), "sown where it fits");
        check(world.sow(type, (*hurts)[0], (*hurts)[1]), "sown where it does not");
        good = bad = type;
    }
    check(good >= 0, "the land has both");
    s.run(400);
    check(world.plants().size() == 1, "the one out of its climate is gone: " + std::to_string(world.plants().size()));
    const Plant first = world.plants().at(0);
    check(first.size > 0, "the other grows");
    s.run(400);
    check(world.plants().at(0).size > first.size, "and goes on");
    check(!world.sow(good, first.x, first.y), "one to a cell");
    check(!world.sow(good, first.x + 1, first.y), "every second cell only");
}

// A hired Karmarama plants on the bio deck; marked, the full plant turns into crates of its goods, which the player
// takes aboard; the script's counters see the plant and the crate.
RE_TEST_DATA(plants_karmarama_to_crate) {
    Station s(game_dir);
    World& world = s.world;
    Guest gardener;
    gardener.race = "karmarama";
    gardener.resident = true;
    gardener.talent = {5, 5, 5};
    world.add_peep(gardener);
    for (int i = 0; i < 60000 && world.plants().empty(); ++i) world.step();
    check(!world.plants().empty(), "it has planted");
    const Plant planted = world.plants().at(0);
    // Any script reads them; that of mission 6 has commands the engine does not know yet (STP-6107).
    const MissionRun script(s.dir, 1);
    const std::string counter = std::string(plant_name(planted.type)) + "_count";
    check(script.read(world, counter) >= 1, counter);

    check(world.mark_harvest(0), "marked");
    const std::array<const char*, 2> yield = plant_yield(planted.type);
    const std::string goods = yield[0] ? yield[0] : yield[1];
    const int before = world.cargo(goods);
    for (int i = 0; i < 200000 && world.cargo(goods) == before; ++i) world.step();
    check(world.cargo(goods) > before, "a crate of " + goods);
    size_t crate = 0;
    while (crate < world.portables.size() &&
           !(world.portables[crate].type == goods && world.portables[crate].deck == Deck::kBio))
        ++crate;
    check(crate < world.portables.size(), "it lies on the bio deck");
    check(world.beam_in(crate), "beamed aboard");
    check(script.read(world, goods + "_count") > before, "the script counts it");
}

// Weak, but with no sick bay to go to: the gardener digs on instead of giving up every second, else the bio deck of
// mission 6 runs out of plants.
RE_TEST_DATA(plants_weak_karmarama_gardens_on) {
    Station s(game_dir);
    World& world = s.world;
    Guest gardener;
    gardener.race = "karmarama";
    gardener.resident = true;
    gardener.talent = {0, 0, 0};  // the longest dig
    gardener.needs.fill(kNeedMost);
    gardener.needs[kBody] = 5000;
    gardener.needs[kDrunkness] = 0;
    world.add_peep(gardener);
    check(world.ill(world.peeps().at(0)), "it needs a sick bay");
    for (int i = 0; i < 6000 && world.plants().empty(); ++i) world.step();
    check(!world.plants().empty(), "it has planted");
}

// The autopilot sets no brush down on a crate. A spot with crates all around is left out, else it waits there for good
// and harvests nothing.
RE_TEST_DATA(autopilot_leaves_out_a_spot_among_crates) {
    Station s(game_dir);
    World& world = s.world;
    const int x = world.span(Deck::kBio).first_cell() + 6, y = 14;
    world.add_portable({"damaged_goods_crate", "", x - 2, y - 2, Deck::kBio});
    check(brushable(world, x, y) && !clear_of_crates(world, x, y), "beside one crate there is room");
    world.add_portable({"damaged_goods_crate", "", x + 2, y + 2, Deck::kSub});
    check(brushable(world, x, y), "crates of another deck do not count");
    world.add_portable({"damaged_goods_crate", "", x + 1, y + 1, Deck::kBio});
    check(!brushable(world, x, y), "among several there is none");
}

// Every kind has meshes in trees.SSM or weeds.SSM under the name the scene asks for.
RE_TEST_DATA(plants_every_kind_is_drawn) {
    const std::string dir = game_dir + "/app";
    StationScene scene(dir, load_mission(dir, 1));
    const Camera camera;
    const size_t empty = scene.view(camera).size();
    for (int type = 0; type < kPlantTypes; ++type) {
        PlantPose pose;
        pose.at = {2048, 4096, 0};
        pose.type = type, pose.size = 1;
        scene.plant({pose});
        check(scene.view(camera).size() > empty, plant_name(type));
    }
}

// The bio deck with plants in the game: they are drawn, and the right button on one marks it for harvest.
RE_TEST_DATA(plants_in_the_picture) {
    // A fixed level: the clock's seed gives another land each run, and with it other plants and triangle counts.
    // The script of mission 6 does not load yet (STP-6107).
    StationPlay play(game_dir + "/app", 1, false, "English", 28u);
    play.set_layout(make_layout(640, 480, 0, true, false));
    play.world.lock(Deck::kBio, false);
    play.deck = Deck::kBio;
    play.camera.use_bio_limits(true);
    play.camera.position = {2048, 5000, -2500};
    play.camera.pitch = 250;
    const Frame bare = play.view(0, false);
    // On every other spot ahead of the camera something that grows there, another kind each time where there is a
    // choice.
    World& world = play.world;
    int type = 0;
    for (int y = 12; y <= 26; y += 4)
        for (int x = 2; x <= 14; x += 4)
            for (int k = 1; k <= kPlantTypes; ++k)
                if (world.plant_growth((type + k) % kPlantTypes, x, y) > 0 &&
                    world.sow((type + k) % kPlantTypes, x, y)) {
                    type = (type + k) % kPlantTypes;
                    break;
                }
    check(world.plants().size() > 4, "sown");
    for (int i = 0; i < 12000; ++i) world.step();
    check(!world.plants().empty(), "some live");
    const Plant first = world.plants().at(0);
    const Frame planted = play.view(0, false);
    check(planted.triangles.size() > bare.triangles.size() + 200, "they are drawn");
    // A shadow is laid over the land, in black only.
    const auto shadows = [](const Frame& frame) {
        return std::count_if(frame.triangles.begin(), frame.triangles.end(), [](const Triangle& t) {
            return t.blend && std::all_of(t.texture->px.begin(), t.texture->px.end(),
                                          [](uint32_t p) { return (p & 0x00FFFFFF) == 0; });
        });
    };
    check(shadows(bare) == 0 && shadows(planted) > 0, "with their shadows");
    const float height = ground_height(world.land(), (first.x + 0.5f) * 256, (first.y + 0.5f) * 256);
    const auto seen = screen_of(play.seen(), {(first.x + 0.5f) * 256, (first.y + 0.5f) * 256, -height});
    check(seen.has_value(), "the first is in front of the camera");
    const Layout& l = play.layout();
    play.point(static_cast<int>(l.x + (*seen)[0] * l.scale), static_cast<int>(l.y + (*seen)[1] * l.scale));
    play.cancel();
    check(std::any_of(world.plants().begin(), world.plants().end(), [](const Plant& p) { return p.harvest; }),
          "the right button marks it");
    const Frame ringed = play.view(0, false);
    check(ringed.triangles.size() > planted.triangles.size(), "with a ring over it");
    const std::unique_ptr<StationPlay> loaded = StationPlay::load(game_dir + "/app", play.save());
    const auto same = [](const Plant& a, const Plant& b) {
        return a.type == b.type && a.x == b.x && a.y == b.y && a.size == b.size && a.harvest == b.harvest;
    };
    check(loaded->world.plants().size() == world.plants().size() &&
              std::equal(world.plants().begin(), world.plants().end(), loaded->world.plants().begin(), same),
          "a saved game keeps them");
    if (shots_folder()) {
        Image picture(kSceneWidth, kSceneHeight);
        draw_scene(ringed.triangles, picture);
        keep_shot("plants", picture);
    }
}

// A ripe plant before a bulkhead takes the right button, although the floor behind the pointer lies past the bulkhead,
// and the leaves beside it still bring up the button that opens it.
RE_TEST_DATA(plants_before_a_bulkhead_are_marked) {
    StationPlay play(game_dir + "/app", 1, false, "English", 28u);
    play.set_layout(make_layout(640, 480, 0, true, false));
    World& world = play.world;
    world.lock(Deck::kBio, false);
    play.deck = Deck::kBio;
    const Span& own = world.span(Deck::kBio);
    world.offer_segment(own.end());
    check(!world.locks(Deck::kBio, own.end()).empty(), "the segment behind is offered");
    play.camera.use_bio_limits(true);
    play.camera.position = {static_cast<float>(own.end_cell() - 10) * kCellSize, 16.5f * kCellSize, -700};
    play.camera.yaw = 1536, play.camera.pitch = 60;
    const int x = own.end_cell() - 2;
    for (int y = 13; y <= 19 && world.plants().empty(); ++y)
        for (int type = 0; type < 18 && world.plants().empty(); type += 2)  // the trees
            if (world.plant_growth(type, x, y) > 0) world.sow(type, x, y);
    check(!world.plants().empty(), "a tree is sown");
    for (int i = 0; i < 12000 && !world.plants().empty() && world.plants()[0].size < world.plants()[0].full; ++i)
        world.step();
    if (world.plants().empty()) return check(false, "it lives");
    const Plant plant = world.plants()[0];
    const Frame frame = play.view(0, false);
    if (shots_folder()) {
        Image picture(kSceneWidth, kSceneHeight);
        draw_scene(frame.triangles, picture);
        keep_shot("plant_before_bulkhead", picture);
    }
    const Vec3 foot{(plant.x + 0.5f) * kCellSize, (plant.y + 0.5f) * kCellSize,
                    -ground_height(world.land(), (plant.x + 0.5f) * kCellSize, (plant.y + 0.5f) * kCellSize)};
    const auto on = screen_of(play.seen(), {foot.x, foot.y, foot.z - 400 * plant.size});  // half its height
    if (!on) return check(false, "it is in view");
    const std::optional<Vec3> floor = pick(play.seen(), (*on)[0], (*on)[1]);
    check(floor && floor->x >= static_cast<float>(own.end_cell()) * kCellSize, "the floor behind it is past the door");
    const auto cancel_at = [&](int px, int py) {
        play.point(px, py);
        play.cancel();
        play.release_cancel();
    };
    cancel_at((*on)[0], (*on)[1]);
    check(world.plants()[0].harvest && !play.hand.door_button(), "the right button on the plant marks it");
    // As high on the leaves, well beside the plant.
    const auto beside = screen_of(play.seen(), {foot.x + 2 * kCellSize, foot.y + 5 * kCellSize, -900});
    if (!beside) return check(false, "the leaves are in view");
    cancel_at((*beside)[0], (*beside)[1]);
    check(play.hand.door_button().has_value(), "the right button on the door brings up its button");
    check(world.plants()[0].harvest, "and leaves the plant marked");
    cancel_at((*on)[0], (*on)[1]);
    check(!play.hand.door_button(), "the next one closes it");
    // The land before the door is no door.
    const auto ground = screen_of(play.seen(), {foot.x - 3 * kCellSize, foot.y + 4 * kCellSize, 0});
    if (!ground) return check(false, "the land is in view");
    cancel_at((*ground)[0], (*ground)[1]);
    check(!play.hand.door_button(), "the land brings up nothing");
}

namespace {

// A visitor who wants nothing a room has, only some fun.
int visitor(World& world, int fun) {
    Guest guest;
    guest.race = "salt_hog";
    guest.needs = {10000, 10000, 10000, 10000, 10000, 10000, fun, 10000, 0};
    world.add_peep(guest);
    return world.peeps().back().number;
}

const Peep& peep_of(const World& world, int number) {
    for (const Peep& p : world.peeps())
        if (p.number == number) return p;
    throw std::runtime_error("the visitor has gone");
}

}  // namespace

// Flat land is moderate and of medium humidity, which a Salt Hog likes: it rides up, stays and has had its fun.
RE_TEST_DATA(biodeck_visitors_enjoy_the_climate_they_like) {
    Station s(game_dir);
    World& world = s.world;
    world.land() = Land(world.land().tuning());
    const int number = visitor(world, 3000);
    bool there = false;
    int before = 0, after = 0;
    for (int round = 0; round < 3000 && !after; ++round) {
        const Peep was = peep_of(world, number);
        world.step();
        const Peep& is = peep_of(world, number);
        there = there || (is.job == Peep::Job::kRomp && is.deck == Deck::kBio);
        if (was.job == Peep::Job::kRomp && is.job != Peep::Job::kRomp) before = was.needs[kFun], after = is.needs[kFun];
    }
    check(there, "it goes to the bio deck");
    check(after - before > 3000, "and has its fun there: " + std::to_string(before) + " to " + std::to_string(after));
    check(world.span(Deck::kBio).has(segment_of(peep_of(world, number).x)), "on an own segment");

    const int hired = visitor(world, 500);  // hiring itself is worth 5000 of it
    for (int round = 0; round < 3000 && peep_of(world, hired).job != Peep::Job::kRomp; ++round) world.step();
    world.energy.stored = 100000;
    check(world.hire(hired) && peep_of(world, hired).job != Peep::Job::kRomp, "hiring ends the visit");
    for (int round = 0; round < 600 && peep_of(world, hired).job != Peep::Job::kRomp; ++round) world.step();
    check(peep_of(world, hired).job == Peep::Job::kRomp, "but residents go there too");
}

// The same wish for a lavotron each time: it comes first when there is little fun to gain, and second to the bio deck
// when there is much.
RE_TEST_DATA(biodeck_competes_with_a_wanted_room) {
    const auto first_goal = [&](int fun) {
        Station s(game_dir);
        World& world = s.world;
        world.land() = Land(world.land().tuning());
        const int x = world.span(Deck::kSub).first_cell() + 9;
        world.add_room({"lavotron", x, 15, Deck::kSub, 0}, room_footprint({"lavotron", x, 15, Deck::kSub, 0}));
        Guest guest;
        guest.race = "salt_hog";
        guest.needs = {10000, 10000, 10000, 10000, 10000, 10000, fun, 3000, 0};
        guest.at = {{x - 2, 15}};
        world.add_peep(guest);
        const int number = world.peeps().back().number;
        for (int round = 0; round < 300; ++round) {
            world.step();
            const Peep::Job job = peep_of(world, number).job;
            if (job == Peep::Job::kGo || job == Peep::Job::kRomp) return job;
        }
        return Peep::Job::kIdle;
    };
    check(first_goal(3000) == Peep::Job::kRomp, "the bio deck first");
    check(first_goal(6900) == Peep::Job::kGo, "the lavotron first");
}

// Hot and wet is little to a Salt Hog: nothing there is worth the ride.
RE_TEST_DATA(biodeck_without_a_liked_segment_nobody_goes) {
    Station s(game_dir);
    World& world = s.world;
    world.land() = Land(world.land().tuning());
    const Span own = world.span(Deck::kBio);
    for (int segment = own.first; segment < own.end(); ++segment) {
        world.land().brush(Land::Quantity::kTemperature, segment * 16 + 8, 16, 40, 100);
        world.land().brush(Land::Quantity::kHumidity, segment * 16 + 8, 16, 40, 100);
    }
    while (!world.land().settled()) world.land().step();
    const int number = visitor(world, 5000);
    for (int round = 0; round < 600; ++round) {
        world.step();
        if (peep_of(world, number).job == Peep::Job::kRomp) return check(false, "it goes nowhere on the bio deck");
    }
}
