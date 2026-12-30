// The loop sound of every working room (docs/mechanik.md, "Room loops").
#include <algorithm>
#include <filesystem>
#include <string>

#include <re/test.h>

#include "platform/files.h"
#include "station_sound.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

// The room on free cells of its deck, six by six where its size is free.
size_t add(World& world, const std::string& type) {
    const Deck deck = type == "temple" ? Deck::kBio : Deck::kMid;
    RoomPlacement room{type, world.span(deck).first_cell() + 1, 2, deck, 0};
    room.along = room.across = 6;
    const Footprint size = room_footprint(room);
    const auto taken = [&] {
        for (int x = room.x; x < room.x + size.along; ++x)
            for (int y = room.y; y < room.y + size.across; ++y)
                if (world.room_at(deck, x, y)) return true;
        return false;
    };
    while (taken()) ++room.x;
    world.add_room(room, size);
    return world.rooms().size() - 1;
}

}  // namespace

RE_TEST_DATA(every_room_loop_of_the_game_is_in_the_table) {
    const std::string dir = game_dir + "/app/data/sfx/hi/sfx/facilities/";
    for (const auto& folder : std::filesystem::directory_iterator(dir)) {
        if (!std::filesystem::exists(folder.path() / "Loop.TFA")) continue;
        const std::string name = folder.path().filename().string();
        check(std::any_of(std::begin(kRoomLoops), std::end(kRoomLoops),
                          [&](const auto& loop) { return loop[1] == name; }),
              "the table has " + name);
    }
    for (const auto [type, folder] : kRoomLoops)
        check(!decode_tfa(read_file(dir + folder + "/Loop.TFA")).samples.empty(),
              std::string("the loop of the ") + type + " is a sound");
}

RE_TEST_DATA(a_room_loop_sounds_only_while_its_room_works) {
    for (const auto [type, folder] : kRoomLoops) {
        const std::string name = type;
        StationPlay play(game_dir + "/app", 7, false, "English", 3u);
        World& world = play.world;
        play.deck = name == "temple" ? Deck::kBio : Deck::kMid;
        check(play.room_loop_volume(name) == 0, "no " + name + ", no sound");
        if (!room_known(name)) continue;
        world.lock(play.deck, false);
        world.energy.stored = 200000;
        const size_t index = add(world, name);
        const Room& room = world.rooms()[index];
        play.camera.position = {(room.at.x + 3) * 256.0f, (room.at.y + 3) * 256.0f + 1500, -1700};
        play.camera.yaw = 0, play.camera.pitch = 300;
        for (int i = 0; i < 20; ++i) world.energy.stored = 200000, world.step();
        check(world.rooms()[index].working(), "the " + name + " works");
        check(play.room_loop_volume(name) > 0, "the " + name + " is heard");
        if (name == "collector") continue;  // it has no switch
        check(world.switch_room(index), "the " + name + " is switched off");
        for (int i = 0; i < 100 && world.rooms()[index].working(); ++i) world.step();
        check(play.room_loop_volume(name) == 0, "and silent");
    }
}
