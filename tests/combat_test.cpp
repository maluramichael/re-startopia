// Fighting between two sides on one station: who goes where, who falls, who runs, with the game's own numbers. With
// STARTOPIA_SHOTS a fight leaves a picture.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include <re/test.h>

#include "gfx/frame.h"
#include "shots.h"
#include "station_play.h"
#include "world/projection.h"
#include "world/save.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

// The station of mission 4 with a port and energy, without its rooms and crates. No script runs.
struct Battle {
    explicit Battle(const std::string& game_dir) : dir(game_dir + "/app"), start(bare(dir)), world(dir, 11, start) {
        add({"collector", 1, 22});
        add({"port", 9, 24});
        world.energy.stored = 50000;
    }
    static MissionStart bare(const std::string& dir) {
        MissionStart start = load_mission(dir, 11);
        start.rooms.clear(), start.portables.clear();
        return start;
    }
    void add(const RoomPlacement& room) { world.add_room(room, room_footprint(room)); }
    // A resident of the station, or with a side an intruder.
    int put(const char* race, int x, int y, int side = 0) {
        Guest guest;
        guest.race = race, guest.resident = true, guest.side = side;
        guest.talent = {3, 3, 3};
        guest.at = {x, y};
        world.add_peep(guest);
        return world.peeps().back().number;
    }
    void steps(int rounds) {
        for (int i = 0; i < rounds; ++i) world.step();
    }
    int left(int side) const {
        return static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(),
                                              [&](const Peep& p) { return p.side == side && fights(p); }));
    }
    int on(Peep::Job job, int target) const {
        return static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(), [&](const Peep& p) {
            return !p.side && p.job == job && p.target == target;
        }));
    }
    Bytes state() {
        Bytes out;
        Archive a(out);
        world.archive(a);
        return out;
    }

    const std::string dir;
    const MissionStart start;
    World world;
};

}  // namespace

RE_TEST_DATA(combat_vermin_and_memaus_cannot_be_marked) {
    Battle battle(game_dir);
    World& world = battle.world;
    world.drop_litter(Deck::kSub, 8, 20);
    battle.steps(185 * World::kRoundsPerSecond);
    world.add_peep({"memau"});
    check(world.vermin().size() == 2 && !world.vermin().front().memau && world.vermin().back().memau,
          "one vermin and one memau");
    const int intruder = battle.put("gor", 2, 17, 1);
    const Bytes before = battle.state();
    for (const Vermin& animal : world.vermin()) world.mark_peep(animal.number, 0, 1);
    check(battle.state() == before, "neither animal takes a mark");
    world.mark_peep(intruder, 0, 1);
    check(world.peep(intruder)->marked[0] == 1, "an intruder takes the same mark");
}

// An intruder is a target at once; the fighters of the station go for it, it shoots back, and the stronger side wins.
// Who falls leaves a body, everybody else runs.
RE_TEST_DATA(combat_two_sides_meet_the_stronger_wins) {
    for (const bool own_stronger : {true, false}) {
        Battle battle(game_dir);
        World& world = battle.world;
        world.offer_segment(world.span(Deck::kSub).end());
        check(world.open_segment(Deck::kSub, world.span(Deck::kSub).end()), "a segment to run to");
        world.hold(1, 1 << (world.span(Deck::kSub).end() & 15));  // the intruders come from next door
        const int own = own_stronger ? 4 : 1, other = own_stronger ? 1 : 4;
        for (int i = 0; i < own; ++i) battle.put("gor", 2 + i, 12);
        for (int i = 0; i < other; ++i) battle.put("gor", 2 + i, 17, 1);
        const int civilian = battle.put("siren", 7, 14);
        bool fled = false;
        int rounds = 0;
        for (; rounds < 6000 && battle.left(0) && battle.left(1); ++rounds) {
            world.step();
            const Peep* const p = world.peep(civilian);
            fled |= p && (p->job == Peep::Job::kPanic || p->job == Peep::Job::kFlee);
        }
        check(battle.left(own_stronger ? 1 : 0) == 0 && battle.left(own_stronger ? 0 : 1) >= 2,
              "the stronger side wins: " + std::to_string(battle.left(0)) + " against " +
                  std::to_string(battle.left(1)) + " after " + std::to_string(rounds) + " rounds");
        check(fled, "the civilian runs");
        check(std::any_of(world.portables.begin(), world.portables.end(),
                          [](const PortablePlacement& p) { return p.type == kDeadBody; }),
              "a body stays");
        battle.steps(200);
        for (const Peep& p : world.peeps()) check(p.job != Peep::Job::kAttack, "nobody shoots on once it is over");
    }
}

// A target gets as many fighters as it has calls; raising and lowering them changes who fights whom.
RE_TEST_DATA(combat_priority_splits_the_fighters) {
    Battle battle(game_dir);
    World& world = battle.world;
    // Two intruders that do not fight, far from the four that do.
    const int first = battle.put("siren", 2, 26, 1), second = battle.put("siren", 13, 26, 1);
    for (int i = 0; i < 4; ++i) battle.put("gor", 4 + 2 * i, 3);
    battle.steps(2 * World::kRoundsPerSecond);
    check(world.peep(first)->marked[0] == 1 && world.peep(second)->marked[0] == 1, "both are marked at once");
    check(battle.on(Peep::Job::kAttack, first) == 1 && battle.on(Peep::Job::kAttack, second) == 1, "one each");
    world.mark_peep(first, 0, 1), world.mark_peep(first, 0, 1);
    check(battle.on(Peep::Job::kAttack, first) == 3 && battle.on(Peep::Job::kAttack, second) == 1,
          "three calls, three fighters: " + std::to_string(battle.on(Peep::Job::kAttack, first)));
    world.mark_peep(first, 0, -1), world.mark_peep(first, 0, -1), world.mark_peep(first, 0, -1);
    check(world.peep(first)->marked[0] == 0 && battle.on(Peep::Job::kAttack, first) == 0, "taken back");
    world.mark_peep(second, 0, 1), world.mark_peep(second, 0, 1), world.mark_peep(second, 0, 1);
    check(battle.on(Peep::Job::kAttack, second) == 4, "all four on the other");
    for (int i = 0; i < 20; ++i) world.mark_peep(second, 0, 1);
    check(world.peep(second)->marked[0] == kMarkMost, "ten calls at most");
}

// A muster point calls fighters to it, civilians stay where they are, and it goes when its last call is taken back.
RE_TEST_DATA(combat_muster_point) {
    Battle battle(game_dir);
    World& world = battle.world;
    for (int i = 0; i < 4; ++i) battle.put("targ", 2 + i, 3);
    const int civilian = battle.put("siren", 8, 3);
    const int muster = world.place_muster(0, Deck::kSub, 10, 18);
    check(muster > 0 && !world.place_muster(0, Deck::kSub, 10, 18), "one a cell");
    battle.steps(100);
    check(battle.on(Peep::Job::kMuster, muster) == 0, "without a call nobody goes");
    world.mark_muster(muster, 1), world.mark_muster(muster, 1);
    check(battle.on(Peep::Job::kMuster, muster) == 2, "two are called");
    const auto there = [&] {
        return std::count_if(world.peeps().begin(), world.peeps().end(),
                             [](const Peep& p) { return std::abs(p.x - 10) <= 1 && std::abs(p.y - 18) <= 1; });
    };
    for (int i = 0; i < 3000 && there() < 2; ++i) world.step();
    check(there() == 2 && world.peep(civilian)->job != Peep::Job::kMuster, "and get there");
    world.mark_muster(muster, -1);
    check(battle.on(Peep::Job::kMuster, muster) == 1, "one fewer");
    world.mark_muster(muster, -1);
    check(world.musters().empty() && battle.on(Peep::Job::kMuster, muster) == 0, "and it is gone");
}

// What an intruder is set on it shoots to pieces; the station's Security Column shoots at the intruder.
RE_TEST_DATA(combat_rooms_take_damage_and_the_column_shoots_intruders) {
    Battle battle(game_dir);
    World& world = battle.world;
    battle.add({"lavotron", 2, 12});
    const size_t lavotron = world.rooms().size() - 1;
    const int intruder = battle.put("gor", 8, 14, 1);
    world.hold(1, 1 << (world.span(Deck::kSub).end() & 15));
    world.mark_room(lavotron, 1, 1);
    battle.steps(10 * World::kRoundsPerSecond);
    check(world.rooms()[lavotron].wear > 0, "the room is damaged");
    const Peep& stood = *world.peep(intruder);
    battle.add({"gunner", stood.x + 1, stood.y + 1});
    const size_t column = world.rooms().size() - 1;
    const int body = world.peep(intruder)->needs[kBody];
    battle.steps(10 * World::kRoundsPerSecond);
    check(world.rooms()[column].fired > 0, "the column shoots");
    const Peep* const p = world.peep(intruder);
    check(!p || p->needs[kBody] < body, "and it hurts");
}

// A laser is strong only near what its side holds: an intruder far from home does a tenth.
RE_TEST_DATA(combat_lasers_are_weak_far_from_home) {
    int taken[2] = {};
    for (const bool next_door : {false, true}) {
        Battle battle(game_dir);
        World& world = battle.world;
        if (next_door) world.hold(1, 1 << (world.span(Deck::kSub).end() & 15));
        battle.put("gor", 8, 14, 1);
        const int victim = battle.put("siren", 8, 17);
        world.mark_peep(victim, 1, 1);
        int& hurt = taken[next_door ? 1 : 0];
        for (int i = 0; i < 600 && hurt < 20; ++i) {
            const int before = world.peep(victim)->needs[kBody];
            world.step();
            hurt = before - world.peep(victim)->needs[kBody];
        }
    }
    check(taken[0] > 0 && taken[1] > 5 * taken[0],
          "a tenth: " + std::to_string(taken[0]) + " against " + std::to_string(taken[1]));
}

// With a room in the way nobody is hit: the fighter walks on until its line is free.
RE_TEST_DATA(combat_no_shot_through_a_wall) {
    Battle battle(game_dir);
    World& world = battle.world;
    check(world.line_of_fire(Deck::kSub, 8, 12, 8, 20), "free before the room stands");
    battle.add({"lavotron", 7, 15});
    check(!world.line_of_fire(Deck::kSub, 8, 12, 8, 20) && !world.line_of_fire(Deck::kSub, 8, 20, 8, 12),
          "the room is in the way, both ways round");
    check(world.line_of_fire(Deck::kSub, 2, 12, 2, 20), "and beside it the line is free");
    const int gor = battle.put("gor", 8, 12);
    const int victim = battle.put("siren", 8, 20, 1);
    int hits = 0;
    for (int i = 0; i < 600 && hits < 3 && world.peep(victim); ++i) {
        const int before = world.peep(victim)->needs[kBody];
        world.step();
        const Peep* const a = world.peep(gor);
        const Peep* const v = world.peep(victim);
        if (!v || v->needs[kBody] >= before - 100) continue;  // a hit takes far more than a round of living does
        ++hits;
        check(world.line_of_fire(Deck::kSub, a->x, a->y, v->x, v->y), "hit through the wall");
    }
    check(hits > 0, "and it gets its shot from elsewhere");
}

// A beam that flies out of reach of what its side holds loses strength on its way; an agent's keeps it.
RE_TEST_DATA(combat_beams_fade_on_their_way) {
    Battle battle(game_dir);
    World& world = battle.world;
    world.hold(1, 1 << 2);  // two segments on: reaches the nearer half of the first one, x from 8
    const int intruder = battle.put("gor", 9, 14, 1);
    Peep p = *world.peep(intruder);
    const double home = world.laser_power(p, 15, 14), away = world.laser_power(p, 3, 14);
    check(home > 0.5 && away < 0.5 * home, "faded: " + std::to_string(home) + " against " + std::to_string(away));
    p.x = 2;
    check(world.laser_power(p, 3, 14) == 0.1, "fired from out of reach it has a tenth");
    p.spy = Peep::kAssassin;
    check(world.laser_power(p, 3, 14) > 0.5, "an agent's keeps its strength");
}

// One shot per run of the race's attack take: a Grekka Targ's is shorter than a Salt Hog's, so it fires faster.
RE_TEST_DATA(combat_races_fire_at_the_rate_of_their_attack_take) {
    int rounds[2] = {};
    const char* const races[2] = {"targ", "salt_hog"};
    for (int i = 0; i < 2; ++i) {
        Battle battle(game_dir);
        World& world = battle.world;
        battle.add({"lavotron", 2, 12});
        const size_t lavotron = world.rooms().size() - 1;
        battle.put(races[i], 8, 14, 1);
        world.hold(1, 1 << (world.span(Deck::kSub).end() & 15));
        world.mark_room(lavotron, 1, 1);
        // From the first hit to the tenth.
        int hits = 0, first = 0;
        for (int round = 1; round < 600 && hits < 10; ++round) {
            const auto before = world.rooms()[lavotron].wear;
            world.step();
            if (world.rooms()[lavotron].wear <= before) continue;
            if (!hits++) first = round;
            rounds[i] = round - first;
        }
        check(hits == 10, std::string(races[i]) + " hits ten times: " + std::to_string(hits));
    }
    check(rounds[0] < rounds[1],
          "targ " + std::to_string(rounds[0]) + " rounds, salt hog " + std::to_string(rounds[1]));
}

// A running fight goes through a saved game and goes on alike.
RE_TEST_DATA(combat_saved_game_keeps_the_fight) {
    Battle battle(game_dir), other(game_dir);
    World& world = battle.world;
    for (int i = 0; i < 3; ++i) battle.put("gor", 2 + i, 12);
    for (int i = 0; i < 3; ++i) battle.put("salt_hog", 2 + i, 20, 1);
    battle.put("siren", 8, 14);
    const int muster = world.place_muster(0, Deck::kSub, 10, 20);
    world.mark_muster(muster, 1);
    battle.steps(5 * World::kRoundsPerSecond);
    const Bytes saved = battle.state();
    Reader in(saved);
    Archive a(in);
    other.world.archive(a);
    check(in.done() && other.state() == saved, "loaded it is the same");
    for (int i = 0; i < 600; ++i) world.step(), other.world.step();
    check(other.state() == battle.state(), "and goes on alike");
}

// The player's means: the left button calls a fighter to the intruder under the pointer, the right one takes it back.
RE_TEST_DATA(combat_clicks_call_fighters) {
    StationPlay play(game_dir + "/app", 1);
    World& world = play.world;
    Guest guest;
    guest.race = "siren", guest.side = 1, guest.at = {8, 14};
    world.add_peep(guest);
    const int intruder = world.peeps().back().number;
    const Layout layout = make_layout(1280, 960, 0, true, false);
    play.set_layout(layout);
    const Peep& p = *world.peep(intruder);
    play.camera.position = {(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, -1500};
    play.camera.pitch = 400;
    play.settle(0);
    const auto seen = screen_of(play.seen(), {(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, -100});
    check(seen.has_value(), "in view");
    play.point(static_cast<int>(layout.x + (*seen)[0] * layout.scale),
               static_cast<int>(layout.y + (*seen)[1] * layout.scale));
    play.press();
    check(world.peep(intruder)->marked[0] == 1, "one call");
    play.press();
    check(world.peep(intruder)->marked[0] == 2, "two");
    play.cancel();
    check(world.peep(intruder)->marked[0] == 1, "one fewer");

    if (!shots_folder()) return;
    // The fighters the station sends, their reticle and a muster point, while the shots fly.
    for (int i = 0; i < 4; ++i) {
        Guest gor;
        gor.race = "gor", gor.resident = true, gor.talent = {3, 3, 3}, gor.at = {4 + 2 * i, 11};
        world.add_peep(gor);
    }
    int muster = 0;
    for (int y = 17; y < 30 && !muster; ++y) muster = world.place_muster(0, Deck::kSub, 4, y);
    check(muster > 0, "a free cell for the muster point");
    world.mark_muster(muster, 1), world.mark_muster(muster, 1);
    world.mark_peep(intruder, 0, 1);
    // To the round in which a laser is under way.
    const auto shooting = [&] {
        return std::any_of(world.peeps().begin(), world.peeps().end(), [](const Peep& o) {
            return o.job == Peep::Job::kAttack && o.busy > 6 && since_shot(o.race, o.busy) == 1;
        });
    };
    for (int i = 0; i < 300 && !shooting(); ++i) world.step();
    Image out(1280, 960);
    compose(play.view(world.round() / 6.0, false), out);
    keep_shot("combat", out, "a picture");
}
