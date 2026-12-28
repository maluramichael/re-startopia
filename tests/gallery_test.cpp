// The Viewing Gallery and the statue of Father Zeodorus: mission 8 counts both, and visitors look out of the gallery's
// window once its shutters have slid open (docs/mechanik.md, "Viewing Gallery").
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include <re/test.h>

#include "gfx/bmp.h"
#include "gfx/layout.h"
#include "station_play.h"
#include "world/class_data.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

void add(World& world, const RoomPlacement& room) {
    world.add_room(room, room_footprint(room));
}

// A picture of the mid deck around a cell, into the folder STARTOPIA_SHOTS names.
void shot(StationPlay& play, int x, const char* name) {
    const char* folder = std::getenv("STARTOPIA_SHOTS");
    if (!folder) return;
    play.deck = Deck::kMid;
    // From the side, where the floor inside shows.
    play.camera.position = {(x - 3) * 256.0f, 3 * 256.0f + 1700, -1500};
    play.camera.yaw = 1792, play.camera.pitch = 270;
    Image picture(kSceneWidth, kSceneHeight);
    // As the game shows it in this round; before the first tick of the run the camera would still be the old one.
    draw_scene(play.view(play.world.round() / double{World::kRoundsPerSecond} + 0.1, false).triangles, picture);
    check(write_bmp(std::string(folder) + "/" + name + ".bmp", picture), "write the picture");
}

}  // namespace

RE_TEST_DATA(mission_8_counts_gallery_and_statues) {
    const auto run = [&](bool statues) {
        StationPlay play(game_dir + "/app", 7, false, "English", 3u);
        World& world = play.world;
        const int x = world.span(Deck::kMid).first_cell() + 4;
        add(world, {"viewing_gallery", x, 0, Deck::kMid, 0});
        if (statues) {
            add(world, {"father_zeodorus", x + 10, 5, Deck::kMid, 0});
            add(world, {"father_zeodorus", x + 12, 5, Deck::kMid, 0});
        }
        check(play.script.read(world, "viewing_gallery_count") == 1, "the script counts the gallery");
        check(play.script.read(world, "father_zeodorus_count") == (statues ? 2 : 0), "and the statues");
        // The script's blocks that weigh the rooms and then say how many of each race the station is to hold.
        play.script.trigger(world, ":peeps200");
        play.script.trigger(world, ":peeps100");
        return play.script.variable("zedem_monk_max");
    };
    const int without = run(false), with = run(true);
    std::printf("  zedem_monk_max %d without statues, %d with two\n", without, with);
    check(with == without + 1, "two statues raise the number of zedem monks by one");
}

// The prices of the class data, and what the trader of the mission calls them.
RE_TEST_DATA(gallery_and_statue_are_for_sale_and_go_where_they_belong) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    check(world.list_price("hard_plan_crate", "viewing_gallery") == 10000, "the gallery's plans");
    check(world.list_price("furniture_plan_crate", "father_zeodorus") == 8000, "the statue");
    world.lock(Deck::kMid, false);
    const Span span = world.span(Deck::kMid);
    int spot = -1;
    for (int x = span.first_cell(); x < span.end_cell() && spot < 0; ++x)
        if (world.can_place({"viewing_gallery", x, 0, Deck::kMid, 0})) spot = x;
    check(spot >= 0, "against the hull it goes");
    check(!world.can_place({"viewing_gallery", spot, 6, Deck::kMid, 0}), "in the middle of the deck it does not");
    std::printf("  at cell %d of the deck from %d\n", spot, span.first_cell());
}

RE_TEST_DATA(a_visitor_looks_out_of_the_viewing_gallery) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    play.set_layout(make_layout(640, 480, 0, true, false));
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    const int x = world.span(Deck::kMid).first_cell() + 4;
    add(world, {"viewing_gallery", x, 0, Deck::kMid, 0});
    const size_t gallery = world.rooms().size() - 1;
    add(world, {"father_zeodorus", x + 9, 4, Deck::kMid, 0});
    const auto steps = [&](int rounds) {
        for (int i = 0; i < rounds; ++i) world.energy.stored = std::max(world.energy.stored, 1000), world.step();
    };
    steps(100);
    check(world.rooms()[gallery].shutter > 0 && world.shutters_moving(Deck::kMid), "the shutters slide open");
    shot(play, x, "shutters_half");
    steps(200);
    check(world.rooms()[gallery].shutter == 880 && !world.shutters_moving(Deck::kMid), "and stay open");

    Guest who;
    who.race = "grey";
    who.needs.fill(kNeedMost);
    who.needs[kFun] = 100;
    who.at = {{world.span(Deck::kSub).first_cell() + 14, 20}};  // it rides up on its own
    world.add_peep(who);
    const int number = world.peeps().back().number;
    const auto find = [&] {
        return std::find_if(world.peeps().begin(), world.peeps().end(),
                            [&](const Peep& p) { return p.number == number; });
    };
    const auto looking = [&] {
        const auto p = find();
        return p != world.peeps().end() && p->job == Peep::Job::kUse && p->target == static_cast<int>(gallery);
    };
    int took = 0;
    while (took < 3000 && !looking()) steps(1), ++took;
    check(looking(), "a visitor who is bored goes in");
    const int fun = find()->needs[kFun], place = find()->place;
    check(place >= 0 && place < kGalleryPlaces, "it has a place at the window");
    steps(60);
    check(looking() && find()->needs[kFun] > fun, "looking out cheers it up");
    shot(play, x, "gallery");
    for (int i = 0; i < 400 && looking(); ++i) steps(1);
    check(!looking(), "and then it goes again");
}

RE_TEST_DATA(a_passing_peep_stops_to_admire_a_statue) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    play.set_layout(make_layout(640, 480, 0, true, false));
    world.lock(Deck::kMid, false);
    const std::vector<int> row =
        load_class_data(game_dir + "/app", 7, {}).mood("MOOD_INC_FURN_MONK", "grey");  // its mind
    check(row.size() == kNeeds && row[kMind] > 0, "the statue's row");
    const int x = world.span(Deck::kMid).first_cell() + 4;
    add(world, {"father_zeodorus", x + 4, 4, Deck::kMid, 0});
    const int statue = static_cast<int>(world.rooms().size()) - 1;
    Guest who;
    who.race = "grey";
    who.needs.fill(9000);
    who.at = {{x + 3, 4}};
    world.add_peep(who);
    const int number = world.peeps().back().number;
    // Where it strolls is its own affair, so it is put back nearby until it has stopped.
    int before = 0, beside = -1, admired = 0;
    bool pictured = false;
    for (int round = 0; round < 6000 && !admired; ++round) {
        Peep& p = *world.peep(number);
        if (p.detour < 0 && (p.deck != Deck::kMid || std::abs(p.x - x - 4) + std::abs(p.y - 4) > 1))
            p.deck = Deck::kMid, p.x = p.from_x = x + 3, p.y = p.from_y = 4;
        const int detour = p.detour, stride = p.stride;
        before = p.needs[kMind];
        world.step();
        const Peep* after = world.peep(number);
        if (!after) break;
        if (after->detour == statue && after->stride > 0) beside = std::abs(after->x - x - 4) + std::abs(after->y - 4);
        if (after->detour == statue && after->stride == 6 && !pictured) shot(play, x + 4, "statue"), pictured = true;
        if (detour == statue && after->detour < 0 && stride > 0) admired = after->needs[kMind] - before;
    }
    check(beside == 1, "it stops beside the statue: " + std::to_string(beside));
    std::printf("  mind up by %d, the row says %d\n", admired, row[kMind]);
    check(admired > row[kMind] - 20 && admired <= row[kMind], "and is the better for it by the row");
}
