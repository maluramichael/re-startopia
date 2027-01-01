// The ring closes: what happens at the seam opposite the start, where the numbers of the segments go from 7 to -8, is
// the same as at every other bulkhead. With STARTOPIA_SHOTS the seam leaves pictures.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include <re/test.h>

#include "gfx/frame.h"
#include "shots.h"
#include "station_play.h"
#include "world/projection.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

void buy(World& world, int n) {
    world.offer_segment(n);
    world.energy.stored = 2 * world.segment_price();
    check(world.open_segment(Deck::kSub, n), "segment " + std::to_string(n));
}

// The station of mission 4, empty but for a droid, with the segments 0 to last.
struct Strip {
    Strip(const std::string& game_dir, int last) : dir(game_dir + "/app"), start(bare(dir)), world(dir, 11, start) {
        for (int n = 1; n <= last; ++n) buy(world, n);
        for (int round = 0; round < 60 * World::kRoundsPerSecond; ++round) world.step();
        check(world.span(Deck::kSub).opened == kBulkheadOpen, "the last bulkhead is open");
    }
    static MissionStart bare(const std::string& dir) {
        MissionStart start = load_mission(dir, 11);
        start.rooms.clear(), start.portables.clear();
        return start;
    }
    // Rounds until a droid has carried a crate from the one column to the other; 0: it did not.
    int carried(int from, int to) {
        world.portables.assign(1, {"ore_crate", "", cell_on_ring(from), 16, Deck::kSub, 0});
        Guest droid;
        droid.race = "scutter", droid.at = {from, 14};
        world.add_peep(droid);
        check(world.carry(0, Deck::kSub, to, 16), "the order");
        for (int round = 1; round < 120 * World::kRoundsPerSecond; ++round) {
            world.step();
            if (world.portables.size() == 1 && world.portables[0].x == cell_on_ring(to)) return round;
        }
        return 0;
    }

    const std::string dir;
    const MissionStart start;
    World world;
};

int differing(const Image& a, const Image& b) {
    int n = 0;
    for (int y = 100; y < 400; ++y)
        for (int x = 100; x < 540; ++x) n += a.at(x, y) != b.at(x, y);
    return n;
}

}  // namespace

RE_TEST(seam_cells_and_segments_count_around_the_ring) {
    check(cell_on_ring(127) == 127 && cell_on_ring(128) == -128 && cell_on_ring(-129) == 127, "cells");
    check(segment_on_ring(8) == -8 && segment_on_ring(-9) == 7 && segment_of(cell_on_ring(128)) == -8, "segments");
    check(way_along(126, -126) == 4 && way_along(-126, 126) == -4 && way_along(3, 10) == 7, "the short way");
    check(grid_cell(130, 5) == grid_cell(-126, 5) && grid_x(grid_cell(130, 5)) == -126, "one number for a cell");
    Span span;
    span.first = 6, span.count = 3, span.moving = 8, span.opened = 0;
    check(span.has(6) && span.has(7) && span.has(-8) && !span.has(-7) && !span.has(5), "a strip over the seam");
    check(span.number_of(-8) == 8 && span.end() == 9 && span.opening(-8) && !span.opening(7), "its last segment");
    span.count = 0;
    check(!span.has(6), "nothing");
    span = {-8, 16, 7};
    span.opened = 0;
    check(span.closed() && span.opening(7) && span.opening(-8) && span.opening(8) && !span.opening(0),
          "the last segment of the ring opens on both sides");
}

RE_TEST(seam_camera_goes_round_a_closed_ring) {
    Camera camera;
    camera.min_x = -kRingLength / 2, camera.max_x = kRingLength / 2;
    camera.position.x = camera.max_x - 300;
    CameraInput right;
    right.right = true;
    bool crossed = false;
    for (int tick = 0; tick < 48; ++tick) {
        const Camera before = camera;
        camera.tick(right);
        const Camera half = Camera::between(before, camera, 0.5f);
        check(std::abs(beside(half.position.x, before.position.x) - before.position.x) < 200, "no jump");
        crossed = crossed || camera.position.x < 0;
    }
    check(crossed, "over the seam");
    // And back to where it was the short way.
    camera.glide_over(kRingLength / 2 - 300, camera.position.y);
    for (int tick = 0; tick < 200 && camera.gliding(); ++tick) {
        camera.tick({});
        check(std::abs(camera.position.x) > kRingLength / 2 - 20000, "not round the whole ring");
    }
    check(std::abs(camera.position.x - (kRingLength / 2 - 300)) < 300, "there");
}

RE_TEST_DATA(seam_is_bought_and_walked_across) {
    Strip strip(game_dir, 8);
    World& world = strip.world;
    const Span& own = world.span(Deck::kSub);
    check(own.first == 0 && own.end() == 9 && own.has(-8) && !own.has(-7), "nine segments in a row");
    check(world.can_place({"lavotron", -120, 10, Deck::kSub, 0}), "building land behind the seam");
    const int there = strip.carried(7 * 16 + 12, 8 * 16 + 4);
    check(there > 0, "a crate goes over the seam: " + std::to_string(there));
    world.portables.clear();
    const int back = strip.carried(8 * 16 + 4, 7 * 16 + 12);
    check(back > 0, "and back: " + std::to_string(back));
    // As long as the same way at another bulkhead.
    Strip other(game_dir, 8);
    const int usual = other.carried(5 * 16 + 12, 6 * 16 + 4);
    check(usual > 0 && std::abs(usual - there) < 10 * World::kRoundsPerSecond,
          "no detour: " + std::to_string(there) + " against " + std::to_string(usual));
}

RE_TEST_DATA(seam_the_last_segment_closes_the_ring) {
    Strip strip(game_dir, 15);
    World& world = strip.world;
    const Span& own = world.span(Deck::kSub);
    check(own.closed(), "all sixteen");
    for (int n = -8; n < 8; ++n) check(own.has(n) && world.holder_of(Deck::kSub, n) == 1, "holds " + std::to_string(n));
    for (const int n : {own.first - 1, own.end()})
        check(!world.beyond(Deck::kSub, n) && !world.can_open(Deck::kSub, n) && world.locks(Deck::kSub, n).empty(),
              "no end is left");
    // From the last one straight into the first.
    const int rounds = strip.carried(15 * 16 + 12, 16 * 16 + 4);
    check(rounds > 0 && rounds < 60 * World::kRoundsPerSecond, "through the last bulkhead: " + std::to_string(rounds));
}

namespace {

// A game with a camera that looks across the bulkhead at the end of a segment.
struct View {
    View(const std::string& game_dir, int mission) : station(game_dir + "/app", mission) {
        station.set_layout(make_layout(640, 480, 0, true, false));
        station.clock = 0;
        station.keys = CameraInput();
    }
    void run(int ticks) {
        for (const int end = tick + ticks; tick < end; ++tick) {
            station.clock = (tick + 0.5) / 24;
            station.run(window);
        }
        station.settle(*station.clock);
    }
    Image look(int segment, const std::string& name) {
        station.camera.position = {(static_cast<float>(segment * kSegmentCellsAlong) + 7) * kCellSize, 16 * kCellSize,
                                   -900};
        station.camera.yaw = 1536, station.camera.pitch = 60;
        run(24);
        while (station.script.shown()) station.script.tick(station.world);
        Image out(kSceneWidth, kSceneHeight);
        compose(station.view(*station.clock, true), out);
        keep_shot(name, out);
        return out;
    }

    StationPlay station;
    Window window{"test", 640, 480, true};
    int tick = 0;
};

constexpr int kDoorSlides = 24 * 45;  // ticks, and some more

}  // namespace

// The segment behind the seam is drawn as behind any other bulkhead: the doors shut before it is bought, a way through
// after that, and the camera goes there.
RE_TEST_DATA(seam_is_drawn_like_any_bulkhead) {
    View view(game_dir, 3);
    StationPlay& station = view.station;
    World& world = station.world;
    for (int n = 1; n < 8; ++n) buy(world, n);
    view.run(kDoorSlides);
    const Image shut = view.look(7, "seam_shut");
    buy(world, 8);
    view.run(kDoorSlides);
    const int seam = differing(shut, view.look(7, "seam_open"));
    check(seam > 40000, "a way through: " + std::to_string(seam));
    view.look(6, "seam_usual_bulkhead");
    check(station.camera.max_x > kRingLength / 2, "the camera may go there");
    view.look(8, "seam_behind");
    const std::optional<Vec3> floor = pick(station.camera, 320, 330);
    check(floor && segment_of(static_cast<int>(std::floor(floor->x / kCellSize))) == 8, "the floor behind the seam");
    station.point(320, 330);
    const std::optional<std::array<int, 2>> cell = station.hand.floor_under(station.seen());
    check(cell && segment_of((*cell)[0]) == -8, "the pointer names the cell as the station does");
}

// Mission 10: behind the seam sits an opponent. Once its bulkhead is broken open its part is in the picture, and the
// player's fighters are called onto what stands there.
RE_TEST_DATA(seam_shows_the_neighbour_behind_it) {
    View view(game_dir, 9);
    StationPlay& station = view.station;
    World& world = station.world;
    view.run(24);
    for (int n = 1; n < 4; ++n) buy(world, n);
    World& second = station.script.part(1);
    second.cede(Deck::kSub, second.segment_numbered(world.first_segment() + 4), world);
    view.run(24);
    for (int n = 5; n < 8; ++n) buy(world, n);
    view.run(kDoorSlides);
    const Image shut = view.look(7, "seam_neighbour_shut");
    const int other = world.neighbour(Deck::kSub, 8);
    check(other > 0, "somebody behind the seam");
    station.script.set_foe(world, other, true);
    view.run(24);
    Guest droid;
    droid.race = "police_scutter", droid.at = {8 * kSegmentCellsAlong - 3, 16};
    world.add_peep(droid);
    check(world.order_lock(8, Deck::kSub, Lock::kBreach), "the order");
    for (int second_of = 0; second_of < 300 && world.lock_order(); ++second_of) view.run(24);
    check(world.open_to(Deck::kSub, 8), "broken open");
    view.run(kDoorSlides);
    const int seen = differing(shut, view.look(7, "seam_neighbour_open"));
    check(seen > 40000, "its part is in the picture: " + std::to_string(seen));
    // A room of theirs, by the pointer on its middle.
    World& theirs = station.script.part(other);
    const int shift = (8 - theirs.segment_numbered(world.first_segment() + 8)) * kSegmentCellsAlong;
    bool called = false;
    for (size_t i = 0; i < theirs.rooms().size() && !called; ++i) {
        const Room& room = theirs.rooms()[i];
        if (room.at.deck != Deck::kSub) continue;
        const Vec3 middle{(static_cast<float>(room.at.x + shift) + static_cast<float>(room.size.along) / 2) * kCellSize,
                          (static_cast<float>(room.at.y) + static_cast<float>(room.size.across) / 2) * kCellSize, 0};
        const std::optional<std::array<int, 2>> at = screen_of(station.seen(), middle);
        if (!at || (*at)[0] < 100 || (*at)[0] >= 540 || (*at)[1] < 60 || (*at)[1] >= 420) continue;
        station.point((*at)[0], (*at)[1]);
        station.press();
        station.release();
        called = theirs.called(theirs.side_for(0)) > 0;
    }
    check(called, "a click calls a fighter onto a room there");
}
