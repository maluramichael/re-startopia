// The management window, the map of the station and the promotion, used with the mouse as a player does. With
// STARTOPIA_SHOTS each state leaves a picture.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"
#include "gfx/raster.h"
#include "station_play.h"
#include "world/projection.h"

using namespace startopia;
using re::test::check;

namespace {

struct Player {
    StationPlay station;
    Window window{"test", 640, 480, true};
    int tick = 0;

    Player(const std::string& game_dir, int mission) : station(game_dir + "/app", mission) {
        station.set_layout(make_layout(640, 480, 0, true, false));
        station.clock = 0;
        station.keys = CameraInput();
        run(48);
        station.take_sounds();
    }
    void run(int ticks) {
        for (const int end = tick + ticks; tick < end; ++tick) {
            station.clock = (tick + 0.5) / 24;
            station.run(window);
        }
        station.settle(*station.clock);
    }
    void at(const Rect& r) { station.point(r.x + r.w / 2, r.y + r.h / 2); }
    void left(const Rect& r) {
        at(r);
        press();
    }
    void press() {
        // VAL's words are not to stand in the way.
        while (station.script.shown()) station.script.tick(station.world);
        station.press();
        station.release();
    }
    bool heard(const std::string& name) {
        const std::vector<std::string> all = station.take_sounds();
        return std::any_of(all.begin(), all.end(), [&](const std::string& s) { return s.find(name) != s.npos; });
    }
    Image shot(const std::string& name) {
        while (station.script.shown()) station.script.tick(station.world);
        Image out(kSceneWidth, kSceneHeight);
        compose(station.view(*station.clock, true), out);
        if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
            check(write_bmp(std::string(folder) + "/" + name + ".bmp", out), "write");
        return out;
    }
};

int differing(const Image& a, const Image& b, const Rect& r) {
    int n = 0;
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) n += a.at(x, y) != b.at(x, y);
    return n;
}

}  // namespace

RE_TEST_DATA(roster_lists_hires_and_promotes) {
    Player play(game_dir, 1);
    StationPlay& station = play.station;
    World& world = station.world;
    Roster& roster = station.roster;
    const auto add = [&](const char* race, std::array<int, 3> talent, bool resident) {
        Guest guest;
        guest.race = race, guest.talent = talent, guest.resident = resident;
        world.add_peep(guest);
        return world.peeps().back().number;
    };
    const int before = static_cast<int>(world.peeps().size());
    const int clever = add("grey", {5, 1, 0}, false), loyal = add("salt_hog", {0, 1, 5}, false),
              poor = add("salt_hog", {0, 0, 0}, false), worker = add("targ", {2, 2, 2}, true);
    check(before == 0, "nobody else is there yet");

    play.left(station.panel.alien_button());
    check(roster.is_open() && play.heard("osd/peepmanagement"), "the button opens the window");
    using List = std::vector<int>;
    List names = roster.listed(world);
    check(names.size() == 3 && std::count(names.begin(), names.end(), worker) == 0, "the visitors");
    const auto name = [&](int number) { return roster.name(*world.peep(number)); };
    check(std::is_sorted(names.begin(), names.end(), [&](int a, int b) { return name(a) < name(b); }), "by name");
    // The name is that of the application.
    const Applications applications(game_dir + "/app", "English");
    check(name(clever) == applications.of("grey", clever).name + " (Grey)", "as in the application: " + name(clever));
    play.shot("roster_visitors");

    play.left(roster.heading(Roster::Column::kSkill));
    check(roster.listed(world).front() == clever, "the most skilled first");
    play.left(roster.heading(Roster::Column::kSkill));
    check(roster.listed(world).back() == clever, "turned round");
    play.left(roster.heading(Roster::Column::kLoyalty));
    check(roster.listed(world) == List({loyal, poor, clever}) || roster.listed(world) == List({loyal, clever, poor}),
          "the most loyal first");
    play.left(roster.heading(Roster::Column::kCost));
    check(roster.listed(world).back() == poor, "the cheapest last");
    play.left(roster.heading(Roster::Column::kName));
    check(roster.listed(world) == names, "by name again");

    play.left(roster.filter(1));
    check(roster.listed(world).size() == 2, "without the greys");
    play.run(48);
    play.left(roster.filter(1));
    check(roster.listed(world).size() == 3, "with them");
    play.left(roster.filter(1));
    check(roster.listed(world) == List({clever}), "a double click leaves only them");
    play.run(48);
    play.left(roster.filter(0));
    play.left(roster.filter(3));

    // Chosen, hired and fired in its panel, which stands beside the list.
    world.energy.stored = 100000;
    play.left(roster.heading(Roster::Column::kCost));
    const auto row_of = [&](int number) {
        const List all = roster.listed(world);
        const auto found = std::find(all.begin(), all.end(), number);
        check(found != all.end() && found - all.begin() < Roster::kRows, "in the window");
        return static_cast<int>(found - all.begin());
    };
    Rect cell = roster.row(row_of(loyal));
    cell.w = 60;
    play.left(cell);
    check(station.hand.peep() == loyal, "a click on the row opens its panel");
    play.shot("roster_chosen");
    play.left(Hand::button(Hand::kPromote));
    check(world.peep(loyal)->rank == 0, "a visitor is not promoted");
    play.left(Hand::button(Hand::kHire));
    check(world.peep(loyal)->resident && play.heard("peeppanel/hire"), "hired");
    check(roster.listed(world).size() == 2, "it leaves the list of visitors");

    // It thinks it is worth two ranks: the squares blink in its panel, the star promotes it.
    const Rect squares{alien_window(640).x + 200, 8 + 70, 8, 42};
    const auto blinks = [&] {
        const Image one = play.shot("alien_wants_promotion_1");
        play.run(4);
        return differing(one, play.shot("alien_wants_promotion_2"), squares) > 0;
    };
    check(blinks(), "it asks for a promotion");
    int stored = world.energy.stored;
    const int price = world.promote_price(*world.peep(loyal));
    play.left(Hand::button(Hand::kPromote));
    check(world.peep(loyal)->rank == 1 && world.energy.stored == stored - price, "promoted and paid");
    check(play.heard("peeppanel/promote1"), "with its sound");
    play.left(Hand::button(Hand::kPromote));
    check(world.peep(loyal)->rank == 2 && !blinks(), "content with the second rank");
    play.shot("alien_promoted");

    station.cancel();
    check(station.hand.peep() < 0 && roster.is_open(), "the right button closes the panel first");
    play.left(roster.tab(Roster::Tab::kResidents));
    check(roster.listed(world).size() == 2, "both residents");
    play.shot("roster_residents");
    // The rank of who waits for a promotion is a button.
    play.left(roster.cost(row_of(worker)));
    check(world.peep(worker)->rank == 1 && station.hand.peep() < 0, "promoted in the list");
    cell = roster.row(row_of(worker)), cell.w = 60;
    play.left(cell);
    play.left(Hand::button(Hand::kFire));
    check(!world.peep(worker)->resident && play.heard("peeppanel/fire"), "fired");
    play.at(roster.portrait());
    station.cancel();

    for (int i = 0; i < 12; ++i) add("salt_hog", {1, 1, 1}, true);
    const List all = roster.listed(world);
    check(all.size() == 13, "more than the window holds");
    play.at(roster.row(3));
    station.wheel = -20;
    play.run(1);
    play.shot("roster_scrolled");
    play.at(roster.row(Roster::kRows - 1));
    play.press();
    check(station.hand.peep() == all.back(), "the wheel goes to the end of the list");
    station.camera.position.x = 1000;
    play.at(roster.portrait());
    play.press();
    check(station.camera.gliding(), "the portrait takes the camera there");
    station.cancel();
    play.at(roster.portrait());
    station.cancel();
    check(!roster.is_open(), "the right button closes the window");
}

// The tabs of the droids and of the overview.
RE_TEST_DATA(roster_droids_and_overview) {
    Player play(game_dir, 1);
    StationPlay& station = play.station;
    World& world = station.world;
    Roster& roster = station.roster;
    using List = std::vector<int>;
    for (const char* kind : {"", kPoliceScutter, ""}) {
        world.buffer.push_back({"scutter_crate", kind});
        bool out = false;
        for (int x = 4; x < 12 && !out; ++x)
            for (int y = 8; y < 20 && !out; ++y) out = world.unpack(world.buffer.size() - 1, x, y, Deck::kSub, 0);
        check(out, "a droid");
    }
    check(world.scuzzers().size() == 3, "three droids");

    play.left(station.panel.alien_button());
    play.left(roster.tab(Roster::Tab::kDroids));
    check(play.heard("general/confirm"), "the tab clicks");
    check(roster.listed(world) == List({0, 2, 1}) || roster.listed(world) == List({1, 0, 2}), "by name");
    const List by_name = roster.listed(world);
    play.left(roster.heading(Roster::Column::kName));
    check((roster.listed(world).front() == 1) != (by_name.front() == 1), "turned round");
    play.left(roster.heading(Roster::Column::kName));
    play.left(roster.portrait());
    check(!station.camera.gliding(), "nobody is chosen yet");
    play.shot("roster_droids");

    play.left(roster.filter(1));
    check(roster.listed(world).size() == 3, "there is no droid with wheels to hide");
    play.left(roster.filter(3));
    check(roster.listed(world) == List({0, 2}), "without the security scuzzer");
    play.run(48);
    play.left(roster.filter(3));

    play.left(roster.row(2));
    check(station.hand.peep() < 0 && roster.hint(world) == "ManagementPeepSelected", "a droid opens no alien panel");
    play.shot("roster_droid_chosen");
    station.camera.position.x = 1000;
    play.left(roster.portrait());
    check(station.camera.gliding(), "the portrait takes the camera to it");
    // The chosen one goes into the pattern buffer and comes back as another.
    check(world.beam_scuzzer(1) && roster.listed(world) == List({0, 2}), "beamed up it is off the list");
    play.shot("roster_droid_beamed");
    station.camera = {};
    play.left(roster.portrait());
    check(!station.camera.gliding(), "nowhere to go to");

    // Nobody there: all is well, and nothing has come in or gone out.
    play.left(roster.tab(Roster::Tab::kOverview));
    check(roster.listed(world).empty(), "no list in the overview");
    const Image empty = play.shot("roster_overview_empty");
    const auto colour = [](const Image& image, const Rect& r, int from_bottom) {
        return image.at(r.x + r.w / 2, r.y + r.h - 1 - from_bottom) & 0xFFFFFF;
    };
    const auto greenish = [](uint32_t c) { return (c >> 8 & 255) > 200 && (c >> 16 & 255) < 60; };
    const auto reddish = [](uint32_t c) { return (c >> 16 & 255) > 200 && (c >> 8 & 255) < 60; };
    for (int i = 0; i < 7; ++i) check(greenish(colour(empty, roster.mood(i), 45)), "a full green bar");

    Guest guest;
    guest.race = "salt_hog";
    guest.needs.fill(kNeedMost);
    guest.needs[kNourishment] = 0, guest.needs[kSoul] = kNeedMost / 2;
    world.add_peep(guest);
    const std::array<float, 8> moods = world.moods();
    check(moods[0] == 1 && moods[1] == 0 && moods[6] == 0.5f && moods[7] == 0.5f,
          "its needs in the order of the icons");
    world.energy.stored = 100000;
    world.energy.earned = world.energy.spent = 0;
    world.energy.take(-5000);
    world.energy.take(300);
    check(world.energy.stored == 104700, "the store");
    while (world.round() % 360 != 359) world.step();
    const int spent = world.energy.spent;
    check(world.balance().earned.back() == 0 && spent >= 300, "the minute is not over");
    world.step();
    check(world.balance().earned.back() >= 5000 && world.balance().spent.back() == spent && world.energy.earned < 5000,
          "a minute in the books");
    // The hog has been hungry for that minute, what the picture shows is set again.
    for (const Peep& p : world.peeps()) {
        world.peep(p.number)->needs.fill(kNeedMost);
        world.peep(p.number)->needs[kNourishment] = 0;
    }
    const Image filled = play.shot("roster_overview");
    check(reddish(colour(filled, roster.mood(1), 0)) && !reddish(colour(filled, roster.mood(1), 25)), "hungry");
    check(greenish(colour(filled, roster.mood(0), 45)), "but healthy");
    check(differing(empty, filled, roster.graph()) > 40, "the last minute is on the graph");
    play.at(roster.graph());
    check(roster.hint(world) == "ManagementGraph", "the name of the graph");
    play.at(roster.mood(7));
    check(roster.hint(world) == "ManagementOverallMood", "the name of the long bar");

    play.left(roster.tab(Roster::Tab::kVisitors));
    check(roster.listed(world).size() == world.peeps().size(), "back to the visitors, with their own filter");
}

// Mission 6 (folder 05): the opponent's segment in its colour, red, beside the player's green one.
RE_TEST_DATA(station_map_shows_who_holds_what) {
    Player play(game_dir, 5);
    StationPlay& station = play.station;
    const int first = station.world.first_segment();
    play.left(station.panel.map_button());
    station.point(320, 300);
    const Image open = play.shot("map_opponent");
    const auto count = [&](int segment, bool red) {
        const std::array<int, 2> p = station.panel.on_map(segment);
        int n = 0;
        for (int y = p[1] - 4; y <= p[1] + 4; ++y)
            for (int x = p[0] - 4; x <= p[0] + 4; ++x) {
                const uint32_t c = open.at(x, y);
                const int r = c >> 16 & 255, g = c >> 8 & 255, b = c & 255;
                n += red ? r > g + 40 && r > b + 40 : g > r + 40 && g > b + 40;
            }
        return n;
    };
    check(count(first, false) > 20 && count(first, true) == 0, "the player's is green");
    check(count(first + 1, true) > 20 && count(first + 1, false) == 0, "the opponent's is red");
    check(count(first + 8, true) == 0 && count(first + 8, false) == 0, "nobody's is neither");
}

RE_TEST_DATA(station_map_moves_the_camera) {
    Player play(game_dir, 1);
    StationPlay& station = play.station;
    World& world = station.world;
    const int first = world.first_segment();
    const Rect energy = station.panel.deck_button(1), corner{0, 0, 107, 103};
    const Image closed = play.shot("map_closed");
    play.left(station.panel.map_button());
    check(play.heard("osd/toggleradar") && station.panel.deck_button(1).x == energy.x + 95, "the map comes out");
    station.point(320, 300);
    const Image open = play.shot("map_open");
    check(differing(closed, open, corner) > 5000, "a picture of it");

    // The player's segment is green, the one across the ring is not.
    const auto green = [&](const Image& image, int segment) {
        const std::array<int, 2> p = station.panel.on_map(segment);
        int n = 0;
        for (int y = p[1] - 4; y <= p[1] + 4; ++y)
            for (int x = p[0] - 4; x <= p[0] + 4; ++x) {
                const uint32_t c = image.at(x, y);
                n += (c >> 8 & 255) > (c >> 16 & 255) + 40 && (c >> 8 & 255) > (c & 255) + 40;
            }
        return n;
    };
    check(green(open, first) > 20 && green(open, first + 8) == 0, "whose segments they are");
    const auto click = [&](int segment) {
        const std::array<int, 2> p = station.panel.on_map(segment);
        station.point(p[0], p[1]);
        play.press();
    };
    click(first + 1);
    check(!station.camera.gliding(), "nothing to go to in a segment of nobody's");

    world.offer_segment(1);
    check(world.open_segment(Deck::kSub, 1), "the second segment");
    play.run(24 * 60);
    const float before = station.camera.position.x;
    click(first + 1);
    check(station.camera.gliding(), "a click moves there");
    play.run(24 * 20);
    const float middle = 1.5f * kSegmentCellsAlong * kCellSize;
    check(std::abs(station.camera.position.x - middle) < 1 && before < middle, "over the middle of it");
    station.point(320, 300);
    const Image moved = play.shot("map_second_segment");
    check(green(moved, first + 1) > 20, "the new segment is on it");
    // The dot has gone from the first segment to the second.
    const auto white = [&](const Image& image, int segment) {
        const std::array<int, 2> p = station.panel.on_map(segment);
        int n = 0;
        for (int y = p[1] - 5; y <= p[1] + 5; ++y)
            for (int x = p[0] - 5; x <= p[0] + 5; ++x) {
                const uint32_t c = image.at(x, y);
                n += std::min({c >> 16 & 255, c >> 8 & 255, c & 255}) > 180;
            }
        return n;
    };
    check(white(open, first) > 3 && white(moved, first) == 0 && white(moved, first + 1) > 3, "the dot is the camera");

    play.left(station.panel.map_button());
    check(station.panel.deck_button(1).x == energy.x, "and goes in again");
}

// The cargo hold at its wall with crates in the shelves, its window, and the bulkhead on the left. STARTOPIA_SHOTS
// keeps the pictures.
RE_TEST_DATA(station_cargo_hold) {
    Player play(game_dir, 3);
    StationPlay& station = play.station;
    World& world = station.world;
    const RoomPlacement at{"cargo_bay", 6, 0, Deck::kSub, 0};
    check(world.can_place(at), "room for it");
    station.camera.position = {8.0f * kCellSize, 14.0f * kCellSize, -1100};
    station.camera.yaw = 0, station.camera.pitch = 60;
    play.run(24);
    play.shot("cargo_hold_before");
    world.add_room(at, room_footprint(at));
    const size_t hold = world.rooms().size() - 1;
    world.energy.stored = 100000;  // the mission's own would not last: an unpowered hold stands still
    for (int i = 0; i < 600 && !world.rooms()[hold].working(); ++i) world.step();
    check(world.rooms()[hold].working(), "it has power");
    play.run(24);
    const Image empty = play.shot("cargo_hold_empty");
    const char* const kinds[] = {"ore_crate", "food_supply_crate", "luxury_item_crate", "industrial_crate"};
    for (int i = 0; i < 16; ++i) {
        PortablePlacement crate{kinds[i % 4], ""};
        crate.rot = i < 8 ? 0.0f : 0.95f;
        check(world.store(hold, crate), "stored");
    }
    // The droid brings them to their places one after the other.
    const std::vector<StoredCrate>& cargo = world.rooms()[hold].at.cargo;
    const auto in_place = [&] {
        return std::count_if(cargo.begin(), cargo.end(), [](const StoredCrate& s) { return !s.waiting; });
    };
    // The world by itself: with the script, VAL's messages would hold the game up.
    for (int i = 0; i < 300 && world.rooms()[hold].droid.state != CargoDroid::State::kStows; ++i) world.step();
    check(world.rooms()[hold].droid.state == CargoDroid::State::kStows, "the droid has one");
    for (int i = 0; i < 2; ++i) world.step();
    play.run(1);
    play.shot("cargo_hold_sorting");
    for (int i = 0; i < 2000 && in_place() < 16; ++i) world.step();
    play.run(1);
    check(in_place() == 16, "all sorted: " + std::to_string(in_place()));
    const Image filled = play.shot("cargo_hold_filled");
    check(differing(empty, filled, {0, 0, 640, 480}) > 2000, "the crates are to be seen");

    const std::optional<std::array<int, 2>> on = screen_of(station.camera, {8.0f * kCellSize, 4.5f * kCellSize, 0});
    check(on.has_value(), "in view");
    if (!on) return;
    station.point((*on)[0], (*on)[1]);
    play.press();
    check(station.hand.hold() == static_cast<int>(hold), "a click opens its window");
    play.shot("cargo_hold_window");
    // Five kinds to choose from; these all are the fifth. Below "back" one row each.
    const Rect freight = Hand::category_row(4);
    station.point(freight.x + 5, freight.y + 5);
    play.press();
    check(station.hand.category() == 4, "the fifth kind");
    play.shot("cargo_hold_list");
    const Rect first = Hand::row(1, 5);
    station.point(first.x + 5, first.y + 5);
    play.press();
    check(world.buffer.size() == 1 && world.rooms()[hold].at.cargo.size() == 15, "a click on a row beams one out");
    check(world.buffer.size() == 1 && world.buffer[0].rot < 0.5f, "the fresher one");

    // With it in hand the middle slot of the panel auctions it.
    const Rect slot = Hand::slot(0), field = Hand::button(Hand::kEdit);
    station.point(slot.x + 5, slot.y + 5);
    play.press();
    check(station.hand.selected() == 0 && station.hand.hold() == static_cast<int>(hold), "in hand, window still up");
    station.point(field.x + 5, field.y + 5);
    play.press();
    check(world.buffer.empty() && world.auctions().size() == 1, "under the hammer");
    play.shot("cargo_hold_auction");

    // A scuzzer brings one from the floor: the barrier opens and it drives in.
    station.cancel();
    station.camera.position = {11.5f * kCellSize, 7.0f * kCellSize, -2200};
    station.camera.yaw = 300, station.camera.pitch = 300;
    world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
    check(world.unpack(world.buffer.size() - 1, 11, 9, Deck::kSub, 0), "a scuzzer unpacked");
    world.add_portable({"ore_crate", "", 8, 8, Deck::kSub, 0});
    world.energy.stored = 100000;
    const Room& built = world.rooms()[hold];
    for (int i = 0; i < 3000 && built.droid.barrier < CargoDroid::kBarrierOpen; ++i) world.step();
    check(built.droid.barrier == CargoDroid::kBarrierOpen, "the barrier opens");
    for (int i = 0; i < 600 && world.scuzzers()[0].busy < World::kStowDrop; ++i) world.step();
    check(world.scuzzers()[0].busy == World::kStowDrop, "the scuzzer drives in");
    play.run(1);
    play.shot("cargo_hold_barrier");
}

// The price on the bulkhead's button (tutorial 2 names none, so 10000): short of it only the message comes, else the
// click takes it.
RE_TEST_DATA(station_bulkhead_price) {
    Player play(game_dir, 31);
    StationPlay& station = play.station;
    World& world = station.world;
    const int end = world.span(Deck::kSub).end_cell();
    station.camera.position = {(end - 9.0f) * kCellSize, 16.0f * kCellSize, -900};
    station.camera.yaw = 1536, station.camera.pitch = 60;
    play.run(24);
    world.offer_segment(world.span(Deck::kSub).end());
    const auto click = [&] {
        const auto on = screen_of(station.camera, {(end - 0.5f) * kCellSize, 15.5f * kCellSize, 0});
        check(on.has_value(), "in view");
        if (!on) return;
        station.point((*on)[0], (*on)[1]);
        station.cancel();
        check(station.hand.door_button().has_value(), "the button is up");
        if (const std::optional<Rect> button = station.hand.door_button()) {
            play.shot("bulkhead_price_" + std::to_string(world.energy.stored));
            const re::ViewRect v = station.layout().place(*button);
            station.point(v.x + v.w / 2, v.y + v.h / 2);
            play.press();
        }
    };
    check(world.segment_price() == 10000, "the default price");
    world.energy.stored = 9999;
    click();
    check(world.segments() == 1 && world.energy.stored == 9999, "short of energy nothing opens");
    check(station.panel.noted().find("10000") != std::string::npos &&
              station.panel.noted().find("9999") != std::string::npos,
          "and the line says the price and what there is");
    play.shot("bulkhead_price_short");
    world.energy.stored = 25000;
    click();
    check(world.segments() == 2 && world.energy.stored == 15000, "the price is taken");
}

// The bulkhead before the first segment too has its button once the script offers it, and the camera may go there.
RE_TEST_DATA(station_left_bulkhead) {
    Player play(game_dir, 3);
    StationPlay& station = play.station;
    World& world = station.world;
    // Seen from the middle towards -x.
    station.camera.position = {9.0f * kCellSize, 16.0f * kCellSize, -900};
    station.camera.yaw = 512, station.camera.pitch = 60;
    play.run(24);
    const Image shut = play.shot("left_bulkhead_shut");
    const auto click = [&] {
        const std::optional<std::array<int, 2>> on =
            screen_of(station.camera, {0.5f * kCellSize, 15.5f * kCellSize, 0});
        check(on.has_value(), "in view");
        if (!on) return;
        station.point((*on)[0], (*on)[1]);
        station.cancel();
        if (const std::optional<Rect> button = station.hand.door_button()) {
            const re::ViewRect v = station.layout().place(*button);
            station.point(v.x + v.w / 2, v.y + v.h / 2);
            play.press();
        }
    };
    click();
    check(world.segments() == 1, "not offered yet");
    world.offer_segment(-1);
    click();
    check(world.segments() == 2 && world.span(Deck::kSub).first == -1, "opened");
    play.run(24 * 10);
    play.shot("left_bulkhead_ajar");
    play.run(24 * 35);
    const Image open = play.shot("left_bulkhead_open");
    check(world.span(Deck::kSub).opened == kBulkheadOpen && differing(shut, open, {100, 100, 440, 300}) > 40000,
          "a way through");
    check(station.camera.min_x < 0, "the camera may go there");
    station.camera.position.x = -6.0f * kCellSize;
    play.run(24);
    check(station.camera.position.x < -5 * kCellSize, "and does");
    play.shot("left_bulkhead_behind");
    station.point(320, 330);
    const std::optional<Vec3> at = pick(station.camera, 320, 330);
    check(at && at->x < 0 && segment_of(static_cast<int>(std::floor(at->x / kCellSize))) == -1,
          "the pointer finds the floor there");
}

// A click that beams nothing up says why: the line at the bottom and the voice, through the whole game.
RE_TEST_DATA(beaming_that_is_refused_is_said) {
    Player play(game_dir, 1);
    StationPlay& station = play.station;
    World& world = station.world;
    const Camera camera = station.seen();
    const std::optional<Vec3> middle = pick(camera, 320, 240);
    check(middle.has_value(), "the floor in the middle");
    const int x = static_cast<int>(middle->x / kCellSize), y = static_cast<int>(middle->y / kCellSize);
    world.portables.assign(1, {"ore_crate", "", x, y, station.deck, 0});
    world.buffer.assign(kBufferSlots, {"junk", "", 0, 0, Deck::kSub, 0});
    const auto at = screen_of(camera, {(x + 0.5f) * kCellSize, (y + 0.5f) * kCellSize, 0});
    check(at.has_value(), "the crate is in the picture");
    station.point((*at)[0], (*at)[1]);
    play.heard("nothing");
    play.press();
    check(world.portables.size() == 1 && world.buffer.size() == kBufferSlots, "it stays");
    check(station.panel.noted() == "Your pattern buffer is full.", "the line at the bottom: " + station.panel.noted());
    check(play.heard("general/patternbufferfull.TFA"), "and the voice");
}
