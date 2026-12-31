// The doors of the rooms of free size: they open for whoever goes through and shut behind it (docs/mechanik.md, "Room
// doors").
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include <re/test.h>

#include "mid_deck_room.h"
#include "world/room_doors.h"

using namespace startopia;
using re::test::check;

namespace {

// A finished room of eight by eight with one door, in its near wall, and the camera before that.
struct RoomWithDoor {
    StationPlay play;
    World& world;
    size_t index = 0;

    RoomWithDoor(const std::string& game_dir, const std::string& type, Deck deck, const std::vector<Fitting>& pieces)
        : play(game_dir + "/app", 7, false, "English", 3u), world(play.world) {
        world.lock(Deck::kMid, false);
        world.energy.stored = 200000;
        const RoomPlacement plan = planned(type, deck, pieces);
        world.add_room(plan, room_footprint(plan));
        index = world.rooms().size() - 1;
        play.deck = deck;
        play.camera.position = {(plan.x + 3.5f) * 256, (plan.y + 8) * 256.0f + 900, -500};
        play.camera.yaw = 0, play.camera.pitch = 170;
    }
    const Room& room() const { return world.rooms()[index]; }
    const RoomDoor& door() const { return room().doors.at(0); }
    bool visits(int number) const {
        const Peep* p = world.peep(number);
        return p && p->job == Peep::Job::kUse && p->target == static_cast<int>(index);
    }
    // One round, and what was heard in it.
    std::vector<std::string> round() {
        world.energy.stored = std::max(world.energy.stored, 100000);
        world.step();
        play.feel_round();
        return play.take_sounds();
    }
    // Rounds until it is so, those sounds of doors that are heard on the way go into heard.
    template <class Done>
    int rounds_until(int most, Done done, std::vector<std::string>& heard) {
        int count = 0;
        for (; count < most && !done(); ++count)
            for (const std::string& sound : round())
                if (sound.find("door.TFA") != std::string::npos) heard.push_back(sound);
        check(done(), "it comes so far");
        return count;
    }

private:
    RoomPlacement planned(const std::string& type, Deck deck, const std::vector<Fitting>& pieces) const {
        const Span span = world.span(deck);
        for (int y = 4; y < 20; ++y)
            for (int x = span.first_cell() + 1; x < span.end_cell() - 1; ++x) {
                RoomPlacement room{type, x, y, deck, 0};
                room.along = 8, room.across = 8;
                if (!world.can_place(room)) continue;
                room.fittings = {{"door", x + 3, y + 7, 2}};
                for (const Fitting& piece : pieces)
                    room.fittings.push_back({piece.type, x + piece.x, y + piece.y, piece.quarter_turns});
                return room;
            }
        check(false, "somewhere it fits: " + type);
        return {};
    }
};

const char* take_of(World& world, int number, Deck deck) {
    const Peep& p = *world.peep(number);
    for (const Figure& figure : figures(world, 0.5f, deck))
        if (std::abs(figure.position.x - (static_cast<float>(p.x) + 0.5f) * 256) < 1 &&
            std::abs(figure.position.y - (static_cast<float>(p.y) + 0.5f) * 256) < 1)
            return figure.take;
    return "";
}

Deck world_deck(const std::string& type) {
    return type == "berth" || type == "sick_bay" || type == "laboratory" ? Deck::kSub : Deck::kMid;
}

const std::string kGeneric = "data/sfx/hi/sfx/facilities/generic/";

}  // namespace

RE_TEST_DATA(a_room_door_opens_for_who_goes_through_and_shuts_behind_it) {
    RoomWithDoor disco(game_dir, "disco", Deck::kMid, {});
    World& world = disco.world;
    std::vector<std::string> heard;
    disco.round();
    check(disco.door().state == RoomDoor::kShut && !disco.door().open, "it is shut");
    shot(game_dir, disco.play, "room_door_0_shut");
    const int guest = add_guest(world, "salt_hog");
    disco.rounds_until(3000, [&] { return disco.visits(guest); }, heard);
    check(heard.empty(), "nothing has moved so far");
    disco.rounds_until(3, [&] { return disco.door().state == RoomDoor::kOpens; }, heard);
    check(heard == std::vector<std::string>{kGeneric + "opendoor.TFA"}, "it is heard once as it opens");
    int waited = 0;
    for (; disco.door().state == RoomDoor::kOpens && waited < 20; ++waited) {
        check(world.peep(guest)->busy == 0, "the guest waits before it");
        // In the last of these rounds it sets off.
        if (waited < 7) check(std::string(take_of(world, guest, Deck::kMid)) == "Stand", "and stands");
        if (waited == 4) shot(game_dir, disco.play, "room_door_1_opens");
        disco.round();
    }
    check(waited == 8, "seven rounds of 16 and one more to 108");
    check(disco.door().state == RoomDoor::kOpen && world.peep(guest)->busy == 1, "then it goes in");
    check(disco.door().open == 108, "through the whole door");
    shot(game_dir, disco.play, "room_door_2_open");
    heard.clear();
    const int open = disco.rounds_until(20, [&] { return disco.door().state == RoomDoor::kShuts; }, heard);
    check(open == 7, "it stays open for DOOR_OPEN_TIME");
    check(heard == std::vector<std::string>{kGeneric + "closedoor.TFA"}, "it is heard once as it shuts");
    check(disco.rounds_until(20, [&] { return disco.door().state == RoomDoor::kShut; }, heard) == 7, "and it is shut");
    check(!disco.door().open && heard.size() == 1, "in silence");

    disco.rounds_until(6000, [&] { return world.peep(guest)->act == Peep::kGoesOff; }, heard);
    heard.clear();
    disco.rounds_until(60, [&] { return disco.door().state == RoomDoor::kOpens; }, heard);
    check(disco.door().outwards && disco.visits(guest), "it opens for the way out too");
    const int busy = world.peep(guest)->busy;
    disco.round();
    check(world.peep(guest)->busy == busy, "the guest waits behind it");
    disco.rounds_until(60, [&] { return !disco.visits(guest); }, heard);
    check(disco.door().state == RoomDoor::kOpen, "the guest is out");
    disco.rounds_until(60, [&] { return disco.door().state == RoomDoor::kShut; }, heard);
    check(heard.size() == 2, "open and shut are heard once each");
}

RE_TEST_DATA(a_sleeper_leaves_its_berth_through_the_door) {
    RoomWithDoor berth(game_dir, "berth", Deck::kSub, {{"bunk", 5, 1, 0}});
    World& world = berth.world;
    std::vector<std::string> heard;
    Guest who;
    who.race = "salt_hog";
    who.needs.fill(kNeedMost);
    who.needs[kSleep] = 100, who.needs[kDrunkness] = 0;
    who.at = {{world.span(Deck::kSub).first_cell() + 14, 20}};
    world.add_peep(who);
    const int guest = world.peeps().back().number;
    berth.rounds_until(3000, [&] { return berth.visits(guest) && hidden(world, *world.peep(guest)); }, heard);
    berth.rounds_until(60, [&] { return berth.door().state == RoomDoor::kShut; }, heard);
    check(heard.size() == 2, "the door has opened and shut");
    world.peep(guest)->needs[kSleep] = kNeedMost;
    berth.rounds_until(5, [&] { return !hidden(world, *world.peep(guest)); }, heard);
    check(berth.visits(guest) && world.peep(guest)->busy < 0, "awake it walks to the door");
    berth.rounds_until(60, [&] { return berth.door().state == RoomDoor::kOpens; }, heard);
    check(berth.visits(guest) && berth.door().outwards, "which opens for it");
    berth.rounds_until(60, [&] { return !berth.visits(guest); }, heard);
    check(berth.door().state == RoomDoor::kOpen, "and it is out");
}

RE_TEST_DATA(the_doors_of_a_room_without_power_stand_open_in_silence) {
    RoomWithDoor disco(game_dir, "disco", Deck::kMid, {});
    World& world = disco.world;
    std::vector<std::string> heard;
    disco.round();
    check(world.switch_room(disco.index), "switched off");
    disco.rounds_until(200, [&] { return disco.door().state == RoomDoor::kOpen; }, heard);
    const int later = world.round() + 40;
    disco.rounds_until(40, [&] { return world.round() == later; }, heard);
    check(disco.door().state == RoomDoor::kOpen && disco.door().open == 108, "it stays open");
    check(heard.empty(), "without a sound");
    check(world.switch_room(disco.index), "switched on again");
    disco.rounds_until(40, [&] { return disco.door().state == RoomDoor::kShut; }, heard);
    check(heard == std::vector<std::string>{kGeneric + "closedoor.TFA"}, "it shuts, and that is heard");
}

RE_TEST_DATA(every_room_door_has_the_sounds_of_the_original) {
    const std::string facilities = "hi/sfx/facilities/";
    const std::vector<std::array<std::string, 3>> sounds = {
        {"berth", "generic/opendoor", "generic/closedoor"},
        {"sick_bay", "generic/opendoor", "generic/closedoor"},
        {"laboratory", "generic/opendoor", "generic/closedoor"},
        {"disco", "generic/opendoor", "generic/closedoor"},
        {"brig", "brig/maindooropen", "brig/maindoorclose"},
        {"beer_bar", "beer bar/opendoor", "beer bar/closedoor"},
        {"slugpartment", "slugpartment/opendoor", "slugpartment/closedoor"},
        {"rough_bar", "", ""},
        {"cocktail_bar", "", ""},
        {"love_nest", "", ""},
    };
    for (const auto& [room, opens, shuts] : sounds) {
        check(room_scalable(room), room + " has doors");
        for (const bool open : {true, false}) {
            const std::string& name = open ? opens : shuts;
            const std::string sound = door_sound(room, open);
            check(sound == (name.empty() ? "" : facilities + name + ".TFA"), "the sound of " + room);
            check(name.empty() || std::filesystem::exists(game_dir + "/app/data/sfx/" + sound), sound + " is there");
        }
    }
}

RE_TEST(a_door_that_shuts_opens_again_for_the_next_one) {
    const RoomDoor::Rules rules;
    RoomDoor door;
    int round = 0;
    const auto step = [&](int rounds) {
        for (int i = 0; i < rounds; ++i) door.step(true, rules, ++round);
    };
    check(!door.ask(false, rules, round), "it has to open first");
    step(8);
    check(door.state == RoomDoor::kOpen && door.ask(false, rules, round), "open");
    step(5);
    check(door.ask(false, rules, round), "whoever asks now");
    step(6);
    check(door.state == RoomDoor::kOpen, "keeps it open");
    step(4);
    check(door.state == RoomDoor::kShuts && door.open == 60, "it shuts");
    const int asked = round;
    check(!door.ask(true, rules, round) && door.state == RoomDoor::kOpens && door.asked == asked, "and opens again");
    step(1);
    check(door.open == 76 && door.outwards, "from where it is, the other way");
    step(20);
    check(!door.ask(false, rules, round) || door.state == RoomDoor::kOpen, "it goes on so");
}

RE_TEST_DATA(the_door_of_the_beer_bar_swings) {
    RoomWithDoor bar(game_dir, "beer_bar", Deck::kMid, {{"beer_bar_bar", 2, 2, 0}});
    World& world = bar.world;
    std::vector<std::string> heard;
    shot(game_dir, bar.play, "beer_bar_door_0_shut");
    const int guest = add_guest(world, "gor");
    bar.rounds_until(3000, [&] { return bar.visits(guest) && bar.door().state == RoomDoor::kOpen; }, heard);
    check(heard == std::vector<std::string>{"data/sfx/hi/sfx/facilities/beer bar/opendoor.TFA"}, "its own sound");
    std::vector<DoorPose> doors = door_poses(world, 1, Deck::kMid);
    check(doors.size() == 1 && doors[0].turn == 540, "both leaves are turned inwards by 95 degrees");
    shot(game_dir, bar.play, "beer_bar_door_1_open");
    check(bar.rounds_until(
              30, [&] { return bar.door().state == RoomDoor::kShuts; }, heard) == 14,
          "it stays open for DOOR_OPEN_TIME_SWING");
    float least = 0, most = 0;
    for (int i = 0; i < 8; ++i) {
        for (const float into : {0.0f, 0.5f})
            for (const DoorPose& door : door_poses(world, into, Deck::kMid))
                least = std::min(least, door.turn), most = std::max(most, door.turn);
        shot(game_dir, bar.play, "beer_bar_door_2_shuts_" + std::to_string(i));
        bar.round();
    }
    check(least < -50 && most > 50, "it swings through and back");
    check(door_poses(world, 1, Deck::kMid).empty(), "and hangs still");
}

RE_TEST_DATA(the_leaves_of_every_room_door_move) {
    const std::vector<std::pair<std::string, bool>> rooms = {
        {"berth", true},        {"sick_bay", true},   {"laboratory", true},    {"disco", true},     {"beer_bar", true},
        {"slugpartment", true}, {"rough_bar", false}, {"cocktail_bar", false}, {"love_nest", false}};
    Camera camera;
    camera.position = {6.5f * kCellSize, 12 * kCellSize + 700, -500};
    camera.pitch = 170;
    for (const auto& room : rooms) {
        const std::string& type = room.first;
        const bool leaves = room.second;
        const Deck deck = world_deck(type);
        MissionStart start;
        start.rooms = {{type, 4, 6, deck, 0, 6, 6, {{"door", 6, 11, 2}}}};
        StationScene scene(game_dir + "/app", start);
        scene.place(start.rooms, {}, {}, {}, false, deck);
        const auto picture = [&](const std::vector<DoorPose>& doors, const char* name) {
            scene.swing(doors);
            Image out(kSceneWidth, kSceneHeight);
            draw_scene(scene.view(camera), out);
            if (shots_folder()) keep_shot("door_" + type + name, out);
            return out.px;
        };
        const auto shut = picture({}, "_shut");
        const auto open = picture({{6, 11, 2, 108, 540}}, "_open");
        check((shut != open) == leaves, type + (leaves ? ": its door opens" : ": it has no leaves"));
        check(picture({{6, 11, 0, 108, 540}}, "_other") == shut, "another side of the cell is another door");
    }
}

RE_TEST_DATA(a_saved_game_keeps_a_door_half_open) {
    RoomWithDoor disco(game_dir, "disco", Deck::kMid, {});
    std::vector<std::string> heard;
    add_guest(disco.world, "salt_hog");
    disco.rounds_until(
        3000, [&] { return disco.world.rooms()[disco.index].doors.size() && disco.door().open > 40; }, heard);
    const auto copy = StationPlay::load(game_dir + "/app", disco.play.save());
    const RoomDoor &was = disco.door(), &is = copy->world.rooms()[disco.index].doors.at(0);
    check(is.state == was.state && is.open == was.open && is.before == was.before && is.waits == was.waits &&
              is.outwards == was.outwards && is.asked == was.asked && is.let_go == was.let_go,
          "just as it was");
}
