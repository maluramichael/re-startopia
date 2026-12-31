// What the tests of the rooms on the entertainment deck share: a station with one such room, its guests and pictures.
#pragma once
#include <algorithm>
#include <cstddef>
#include <string>

#include <re/test.h>

#include "gfx/layout.h"
#include "shots.h"
#include "station_play.h"
#include "world/station.h"
#include "world/world.h"

inline startopia::RoomPlacement planned(const startopia::World& world, const std::string& type, int quarter_turns = 0) {
    const startopia::Span span = world.span(startopia::Deck::kMid);
    for (int y = 4; y < 20; ++y)
        for (int x = span.first_cell() + 1; x < span.end_cell() - 1; ++x) {
            const startopia::RoomPlacement room{type, x, y, startopia::Deck::kMid, quarter_turns};
            if (world.can_place(room)) return room;
        }
    re::test::check(false, "somewhere it fits: " + type);
    return {};
}

inline void add_scuzzers(startopia::World& world) {
    using startopia::Deck;
    const int x = world.span(Deck::kSub).first_cell() + 6;
    for (int i = 0; i < 4; ++i) {
        world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
        re::test::check(world.unpack(world.buffer.size() - 1, x + i, 16, Deck::kSub, 0), "a scuzzer");
    }
}

// Somebody who wants nothing but fun. Returns its number.
inline int add_guest(startopia::World& world, const char* race) {
    startopia::Guest who;
    who.race = race;
    who.needs.fill(startopia::kNeedMost);
    who.needs[startopia::kFun] = 100;
    who.needs[startopia::kDrunkness] = 0;
    who.at = {{world.span(startopia::Deck::kSub).first_cell() + 14, 20}};
    world.add_peep(who);
    return world.peeps().back().number;
}

// Goes on until something is so, at most that many rounds, and never runs out of energy.
template <class Done>
bool step_until(startopia::World& world, int rounds, Done done) {
    for (int i = 0; i < rounds && !done(); ++i)
        world.energy.stored = std::max(world.energy.stored, 100000), world.step();
    return done();
}

// A station with the finished room and nobody in it.
struct MidDeckRoom {
    startopia::StationPlay play;
    startopia::World& world;
    size_t index = 0;

    MidDeckRoom(const std::string& game_dir, const std::string& type, int quarter_turns = 0)
        : play(game_dir + "/app", 7, false, "English", 3u), world(play.world) {
        world.lock(startopia::Deck::kMid, false);
        world.energy.stored = 200000;
        const startopia::RoomPlacement plan = planned(world, type, quarter_turns);
        world.add_room(plan, startopia::room_footprint(plan));
        index = world.rooms().size() - 1;
        play.deck = startopia::Deck::kMid;
    }
    const startopia::Room& room() const { return world.rooms()[index]; }
    bool visits(int number) const {
        const startopia::Peep* p = world.peep(number);
        return p && p->job == startopia::Peep::Job::kUse && p->target == static_cast<int>(index);
    }
    // At the middle of the room, so high over its floor, from so far away.
    void look(int yaw, int pitch, float high, float away) {
        play.camera.yaw = yaw, play.camera.pitch = pitch;
        const startopia::Vec3 ahead = play.camera.forward();
        play.camera.position = {
            (static_cast<float>(room().at.x) + static_cast<float>(room().size.along) / 2) * 256 - ahead.x * away,
            (static_cast<float>(room().at.y) + static_cast<float>(room().size.across) / 2) * 256 - ahead.y * away,
            -high - ahead.z * away};
    }
};

// As the game shows the saved station, so far into its next round (0 to 1).
inline startopia::Image picture_of(const std::string& game_dir, startopia::StationPlay& play, double fraction) {
    const auto copy = startopia::StationPlay::load(game_dir + "/app", play.save());
    copy->set_layout(startopia::make_layout(640, 480, 0, true, false));
    copy->deck = startopia::Deck::kMid;
    copy->camera = play.camera;
    startopia::Image picture(startopia::kSceneWidth, startopia::kSceneHeight);
    const double seconds = (copy->world.round() + fraction) / startopia::World::kRoundsPerSecond;
    draw_scene(copy->view(seconds, false).triangles, picture);
    return picture;
}

// Such a picture into the folder STARTOPIA_SHOTS names.
inline void shot(const std::string& game_dir, startopia::StationPlay& play, const std::string& name) {
    if (shots_folder()) keep_shot(name, picture_of(game_dir, play, 0.5));
}
