// The brig, its guards and what they are for: convicts, bombs and assassins, with the game's own numbers. With
// STARTOPIA_SHOTS the moments leave a picture.
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <re/test.h>

#include "gfx/bmp.h"
#include "gfx/frame.h"
#include "world/mission_run.h"
#include "world/save.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

constexpr int kSixty = 60 * World::kRoundsPerSecond;

// The station of mission 4 with a port, energy and what a test puts there. No script runs.
struct Prison {
    explicit Prison(const std::string& game_dir) : dir(game_dir + "/app"), start(bare(dir)), world(dir, 11, start) {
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
    void add_brig(int cells_a_row) {
        const std::optional<RoomPlacement> plan = brig_plan(world, cells_a_row);
        check(plan.has_value(), "there is room for a brig");
        add(*plan);
    }
    void add_police(int n) {
        for (int y = 12; y < 22 && n > 0; ++y)
            for (int x = 2; x < 15 && n > 0; x += 2) {
                if (!world.free_cell(Deck::kSub, x, y)) continue;
                world.buffer.push_back({"scutter_crate", kPoliceScutter, 0, 0, Deck::kSub, 0});
                check(world.unpack(world.buffer.size() - 1, x, y, Deck::kSub, 0), "a security scuzzer");
                --n;
            }
        check(!n, "a place for each");
    }
    int add_peep(const Guest& guest) {
        world.add_peep(guest);
        return world.peeps().back().number;
    }
    int add_convict(const char* race) {
        Guest guest;
        guest.race = race, guest.convict = true, guest.transport = 1 << 6;
        return add_peep(guest);
    }
    int in_cells() const {
        return static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(),
                                              [&](const Peep& p) { return world.locked_up(p); }));
    }
    // How many rounds until it holds, -1 if it never does.
    template <class Condition>
    int until(const Condition& holds, int most) {
        for (int i = 0; i <= most; ++i, world.step())
            if (holds()) return i;
        return -1;
    }
    Bytes state() {
        Bytes out;
        Archive a(out);
        world.archive(a);
        return out;
    }

    // Seen from above and in front of a cell of the floor.
    void picture(const std::string& name, float x, float y, float height = 1500, int pitch = 330,
                 const std::vector<Ghost>& ghosts = {}) {
        const char* folder = std::getenv("STARTOPIA_SHOTS");
        if (!folder) return;
        if (!scene) scene = std::make_unique<StationScene>(dir, start);
        std::vector<RoomPlacement> rooms;
        for (const Room& r : world.rooms()) rooms.push_back(r.at);
        scene->place(rooms, world.portables, world.litter());
        scene->guard(security(world, 0));
        scene->range(range_rings(world, ghosts));
        Camera camera;
        camera.position = {x * kCellSize, y * kCellSize, -height};
        camera.pitch = pitch;
        Frame frame;
        frame.triangles = scene->view(camera, world.round() / 6.0, true, ghosts, figures(world, 0));
        Image out(kSceneWidth, kSceneHeight);
        compose(frame, out);
        check(write_bmp(std::string(folder) + "/" + name + ".bmp", out), "write " + name);
    }

    const std::string dir;
    const MissionStart start;
    World world;
    std::unique_ptr<StationScene> scene;
};

}  // namespace

// Four cells, five convicts: each cell gets one, who stays 400 rounds, counts as rehabilitated and leaves.
RE_TEST_DATA(security_brig_holds_one_convict_a_cell) {
    Prison prison(game_dir);
    World& world = prison.world;
    prison.add_brig(2);
    prison.add_police(3);
    check(world.free_cells() == 4, "four cells");
    prison.picture("brig_empty", 6.5f, 8.5f, 1500, 400);
    const char* const races[] = {"grey", "salt_hog", "gor", "siren", "zedem_monk"};
    int first = 0;
    for (const char* race : races) {
        const int number = prison.add_convict(race);
        if (!first) first = number;
    }
    check(world.convict_count() == 5, "five convicts");
    int most = 0, walking = -1, locked = -1, freed = -1;
    for (int round = 0; round < 3000 && world.rehabilitated() < 1; ++round) {
        world.step();
        most = std::max(most, prison.in_cells());
        const Peep* const p = world.peep(first);
        if (p && walking < 0 && p->job == Peep::Job::kGo)
            walking = round, prison.picture("brig_led", static_cast<float>(p->x), static_cast<float>(p->y) + 5, 900);
        if (p && locked < 0 && world.locked_up(*p)) locked = round;
        if (most == 4 && freed < 0)
            freed = round, prison.picture("brig_full", 6.5f, 8.5f, 1500, 400),
            prison.picture("brig_far", 6.5f, 14, 1600, 260);
        // Never two in one cell.
        for (const Peep& a : world.peeps())
            for (const Peep& b : world.peeps())
                if (a.number < b.number && a.job == Peep::Job::kUse && b.job == Peep::Job::kUse && a.target == b.target)
                    check(a.place != b.place, "a cell of its own");
    }
    check(most == 4 && world.free_cells() + most >= 4, "all four cells are used, " + std::to_string(most));
    check(world.rehabilitated() == 1 && world.rehabilitated(6) == 1 && world.escaped() == 0, "one has served");
    check(prison.until([&] { return world.rehabilitated() == 5 || world.escaped() > 0; }, 6000) >= 0,
          "the fifth gets a cell once one is free");
    check(world.rehabilitated() == 5 && world.convict_count() == 0, "all have served");
    check(prison.until([&] { return world.peeps().empty(); }, 2000) >= 0 && world.escaped() == 0,
          "they leave the station, and that is no escape");
}

// The length of the sentence and what a hired one does afterwards.
RE_TEST_DATA(security_sentence_and_after) {
    Prison prison(game_dir);
    World& world = prison.world;
    prison.add_brig(2);
    prison.add_police(2);
    const int number = prison.add_convict("grey");
    check(!world.hire(number), "a convict cannot be hired");
    check(prison.until([&] { return world.locked_up(*world.peep(number)); }, 2000) >= 0, "in its cell");
    check(hidden(world, *world.peep(number)), "out of sight");
    const int served = prison.until([&] { return world.rehabilitated() == 1; }, 1000);
    check(served >= kSentence * kSentenceRounds - 10 && served <= kSentence * kSentenceRounds + 10,
          "400 rounds: " + std::to_string(served));
    check(prison.until([&] { return !world.locked_up(*world.peep(number)); }, 20) >= 0, "the door opens");
    check(world.hire(number), "and then it can be hired");
    for (int i = 0; i < 3 * kSixty; ++i) world.step();
    const Peep* const p = world.peep(number);
    check(p && p->resident && !p->crime && p->job != Peep::Job::kLeave, "who is hired stays");
}

// Without cells nobody is led away: a convict leaves as it came and counts as escaped, a thief is sent away.
RE_TEST_DATA(security_without_cells) {
    Prison prison(game_dir);
    World& world = prison.world;
    prison.add_police(2);
    const int number = prison.add_convict("grey");
    check(prison.until([&] { return !world.peep(number); }, 200 * kSixty) >= 0, "the convict is gone");
    check(world.escaped() == 1 && world.escaped(6) == 1 && world.rehabilitated() == 0, "an escape");

    Guest thief;
    thief.race = "salt_hog";
    const int criminal = prison.add_peep(thief);
    check(prison.until([&] { return world.peep(criminal)->job == Peep::Job::kIdle; }, 600) >= 0, "it looks around");
    world.peep(criminal)->crime = 60;
    check(prison.until([&] { return !world.peep(criminal); }, 20 * kSixty) >= 0, "the criminal has to go");
    check(world.escaped() == 1, "which is no escape");
}

// A bomb is defused by the security, else it hurts who is near and wears the rooms; in the buffer it does not tick.
RE_TEST_DATA(security_bombs) {
    Prison prison(game_dir);
    World& world = prison.world;
    const auto lay = [&](int x, int y, int rounds) {
        PortablePlacement bomb{"bomb", "", x, y, Deck::kSub, 0};
        bomb.fuse = world.round() + rounds;
        world.portables.push_back(bomb);
    };
    const auto bomb = [&] {
        return std::find_if(world.portables.begin(), world.portables.end(),
                            [](const PortablePlacement& p) { return p.type == "bomb"; });
    };
    lay(7, 23, 100);
    const int wear = world.rooms().at(0).wear;
    prison.picture("bomb", 7.5f, 24.5f, 400, 260);
    check(prison.until([&] { return !world.blasts().empty(); }, 200) == 100, "it goes off in its round");
    check(bomb() == world.portables.end(), "and is gone");
    for (int i = 0; i < 3; ++i) world.step();
    prison.picture("bomb_blast", 7.5f, 28, 1300, 300);
    check(world.rooms().at(0).wear > wear, "the collector beside it is worse for it");
    check(prison.until([&] { return world.blasts().empty(); }, 30) >= 0, "the smoke is gone");

    lay(5, 15, 60);
    check(world.beam_in(static_cast<size_t>(bomb() - world.portables.begin())), "into the buffer");
    for (int i = 0; i < 500; ++i) world.step();
    check(world.buffer.size() == 1 && world.blasts().empty(), "where it does not go off");
    check(world.put_down(0, Deck::kSub, 5, 15), "back on the floor");
    const int left = prison.until([&] { return !world.blasts().empty(); }, 200);
    check(left >= 55 && left <= 62, "the rest of its time: " + std::to_string(left));

    prison.add_police(2);
    lay(4, 13, 300);
    check(prison.until([&] { return bomb() != world.portables.end() && !bomb()->fuse; }, 299) >= 0, "defused in time");
    for (int i = 0; i < 400; ++i) world.step();
    check(bomb() != world.portables.end() && world.blasts().empty(), "it stays where it is");
}

// An assassin shoots at a resident until the guards see it; then it is arrested and serves like the others.
RE_TEST_DATA(security_assassin) {
    Prison prison(game_dir);
    World& world = prison.world;
    prison.add_brig(2);
    const auto spot = [&](RoomPlacement room) {
        for (room.y = 1; room.y < 24; ++room.y)
            for (room.x = 1; room.x < 15; ++room.x)
                for (room.quarter_turns = 0; room.quarter_turns < 4; ++room.quarter_turns)
                    if (world.can_place(room)) return room;
        check(false, "no place for " + room.type);
        return room;
    };
    prison.add(spot({"securitycontrol", 0, 0}));
    for (int i = 0; i < 2; ++i) {
        Guest guard;
        guard.race = "gor", guard.resident = true, guard.talent = {5, 5, 5};
        prison.add_peep(guard);
    }
    check(prison.until([&] { return world.guards() == 2; }, 1500) >= 0, "two guards at their posts");
    const Room& control = world.rooms().back();
    prison.picture("security_control", control.at.x + control.size.along / 2.0f,
                   control.at.y + control.size.across + 4.0f, 2200, 380);
    Guest guest;
    guest.race = "grey", guest.resident = true;
    const int victim = prison.add_peep(guest);
    guest.race = "salt_hog", guest.resident = false, guest.spy = Peep::kAssassin;
    const int assassin = prison.add_peep(guest);
    check(prison.until([&] { return world.peep(assassin)->job == Peep::Job::kAttack; }, 2000) >= 0, "it has a victim");
    const auto shot = [&] {
        const SecurityPose now = security(world, 0);
        return !now.shots.empty() && now.shots[0].age == 1;
    };
    check(prison.until(shot, 2000) >= 0, "it shoots");
    if (const Peep* p = world.peep(assassin)) prison.picture("laser", p->x + 0.5f, p->y + 4.0f, 900, 330);
    prison.add_police(4);
    check(prison.until([&] { return world.peep(assassin) && world.peep(assassin)->crime > 0; }, 4000) >= 0, "seen");
    check(prison.until([&] { return world.rehabilitated() == 1; }, 4000) >= 0, "arrested, and it has served");
    check(world.peep(assassin) && world.peep(assassin)->spy == Peep::kNoSpy, "it is an ordinary guest again");
    check(world.peep(victim) || world.deaths(), "whatever became of the victim");
}

// Everything of it goes through a saved game, and both go on alike.
RE_TEST_DATA(security_saved_and_changed) {
    Prison prison(game_dir), other(game_dir);
    World& world = prison.world;
    prison.add_brig(2);
    prison.add_police(3);
    prison.add({"gunner", 3, 14});
    for (const char* race : {"grey", "gor", "siren"}) prison.add_convict(race);
    Guest guest;
    guest.race = "gor", guest.spy = Peep::kSaboteur;
    prison.add_peep(guest);
    check(prison.until([&] { return prison.in_cells() == 2; }, 3000) >= 0, "two are in their cells");
    const Bytes saved = prison.state();
    Reader in(saved);
    Archive a(in);
    other.world.archive(a);
    check(in.done() && other.state() == saved, "loaded it is the same");
    for (int i = 0; i < 1500; ++i) world.step(), other.world.step();
    check(other.state() == prison.state(), "and goes on alike");
}

// The Security Column keeps an eye on whoever is near and shoots the agents among them, at its running cost; an agent
// that is shot shoots back at it.
RE_TEST_DATA(security_column_shoots_agents_only) {
    Prison prison(game_dir);
    World& world = prison.world;
    RoomPlacement turned{"gunner", 7, 10};
    turned.quarter_turns = 2;  // closed, it is seen from behind, as in the recording the picture is held against
    prison.add(turned);
    const size_t at = world.rooms().size() - 1;
    const auto column = [&]() -> const Room& { return world.rooms()[at]; };
    check(column().running_cost == 4 * 200, "running cost: " + std::to_string(column().running_cost));
    check(prison.until([&] { return column().working(); }, 100) >= 0 && world.column_range() == 3, "it has power");
    for (int i = 0; i < 8; ++i) world.step();  // closed again
    prison.picture("column_closed", 8.0f, 14.5f, 1300, 330);

    Guest guest;
    guest.race = "siren", guest.resident = true, guest.at = {{8, 13}};
    const int calm = prison.add_peep(guest);
    world.peep(calm)->halted = world.round() + 500;
    check(prison.until([&] { return column().watches == calm; }, 3 * World::kRoundsPerSecond) >= 0, "it looks");
    for (int i = 0; i < kSixty; ++i) world.step();
    check(column().fired < 0, "and does not shoot at a resident");

    guest.race = "grey", guest.resident = false, guest.spy = Peep::kSaboteur, guest.at = {{9, 12}};
    const int agent = prison.add_peep(guest);
    world.peep(agent)->halted = world.round() + 30;
    const int body = world.peep(agent)->needs[kBody];
    check(prison.until([&] { return column().fired > 0; }, 30) >= 0, "it shoots the agent");
    check(column().watches == agent, "which comes before anybody else");
    check(world.peep(agent)->needs[kBody] < body - 1000, "and is hurt");
    check(world.peep(agent)->job == Peep::Job::kSmash, "the agent fights back");
    check(security(world, 0).shots.size() == 1, "the shot is drawn");
    world.step();
    prison.picture("column_shot", 8.0f, 17.0f, 1500, 330);
    for (int i = 0; i < 40; ++i) world.step();
    prison.picture("column_up", 8.0f, 17.0f, 1500, 330);
    const int wear = column().wear;
    check(prison.until([&] { return column().wear > wear; }, 200) >= 0, "and damages the column");
}

// The ring round a Security Column: blue while it is placed and built, at the range of one without guards; a built one
// sends a green ring out to its range every 256 rounds.
RE_TEST_DATA(security_column_shows_its_range) {
    Prison prison(game_dir);
    World& world = prison.world;
    const RoomPlacement plan{"gunner", 7, 10};
    const std::vector<Ghost> held{{7, 10, 2, 2, true, Ghost::kPlan, plan}};
    const float cells = 3 * kCellSize;
    std::vector<RangeRing> rings = range_rings(world, held);
    check(rings.size() == 1 && rings[0].radius == cells && rings[0].colour[2] > 0 && rings[0].colour[1] == 0,
          "blue in the hand");
    check(rings[0].middle.x == 8 * kCellSize && rings[0].middle.y == 11 * kCellSize, "round its middle");
    prison.picture("column_placed", 8.0f, 17.0f, 1900, 330, held);

    prison.add(plan);
    check(prison.until([&] { return world.rooms().back().working(); }, 100) >= 0, "it has power");
    while (world.round() % 256) world.step();
    check(range_rings(world, {}).at(0).radius == 0, "green starts in the middle");
    for (int i = 0; i < 40; ++i) world.step();
    const float half = range_rings(world, {}).at(0).radius;
    check(half > 0.4f * cells && half < 0.55f * cells, "grows: " + std::to_string(half));
    for (int i = 0; i < 80; ++i) world.step();
    rings = range_rings(world, {});
    check(rings.at(0).radius > 0.95f * cells && rings[0].colour[1] == 127 / 255.0f && rings[0].colour[2] == 0,
          "out to the range");
    prison.picture("column_range", 8.0f, 17.0f, 1900, 330);
    for (int i = 0; i < 22; ++i) world.step();
    check(range_rings(world, {}).at(0).colour[1] == 7 / 255.0f, "fades");
    world.step();
    check(range_rings(world, {}).empty(), "and is gone until the next one");
    check(range_rings(world, {}, Deck::kMid).empty(), "not on another deck");
}

// A criminal within range is reported to the security scuzzers.
RE_TEST_DATA(security_column_reports_criminals) {
    Prison prison(game_dir);
    World& world = prison.world;
    prison.add({"gunner", 7, 10});
    prison.add_police(1);
    Guest guest;
    guest.race = "siren", guest.at = {{8, 13}};
    const int thief = prison.add_peep(guest);
    world.peep(thief)->crime = 60;
    world.peep(thief)->halted = world.round() + 2000;
    check(prison.until(
              [&] {
                  return std::any_of(world.scuzzers().begin(), world.scuzzers().end(), [&](const Scuzzer& s) {
                      return s.job == Scuzzer::Job::kArrest && s.target == thief;
                  });
              },
              2000) >= 0,
          "a scuzzer comes");
    check(world.rooms().back().fired < 0, "the column leaves it to the scuzzer");
}

// Who is shot at panics and runs; a gor shoots back, and one that sees the deed joins in.
RE_TEST_DATA(security_residents_panic_or_fight_back) {
    const auto scene = [&](Prison& prison, const char* race, std::array<int, 2> at) {
        Guest guest;
        guest.race = race, guest.resident = true, guest.talent = {3, 3, 5}, guest.at = at;
        return prison.add_peep(guest);
    };
    const auto assassin = [&](Prison& prison) {
        Guest guest;
        guest.race = "salt_hog", guest.spy = Peep::kAssassin, guest.at = {{8, 12}};
        return prison.add_peep(guest);
    };
    {
        Prison prison(game_dir);
        World& world = prison.world;
        const int siren = scene(prison, "siren", {6, 12});
        assassin(prison);
        check(prison.until([&] { return world.peep(siren)->job == Peep::Job::kPanic; }, 600) >= 0, "the siren panics");
        const int x = world.peep(siren)->x, y = world.peep(siren)->y;
        check(prison.until([&] { return world.peep(siren)->x != x || world.peep(siren)->y != y; }, 60) >= 0,
              "and runs");
        prison.picture("panic", world.peep(siren)->x + 0.5f, world.peep(siren)->y + 4.0f, 900, 330);
    }
    {
        Prison prison(game_dir);
        World& world = prison.world;
        const int gor = scene(prison, "gor", {6, 12});
        const int killer = assassin(prison);
        const int body = world.peep(killer)->needs[kBody];
        check(prison.until(
                  [&] { return world.peep(gor)->job == Peep::Job::kAttack && world.peep(gor)->target == killer; },
                  600) >= 0,
              "the gor fights back");
        check(prison.until([&] { return !world.peep(killer) || world.peep(killer)->needs[kBody] < body - 300; }, 900) >=
                  0,
              "and hurts the assassin");
        if (const Peep* p = world.peep(gor)) prison.picture("fight", p->x + 0.5f, p->y + 4.0f, 900, 330);
    }
    {
        Prison prison(game_dir);
        World& world = prison.world;
        scene(prison, "siren", {6, 12});
        const int killer = assassin(prison);
        check(prison.until([&] { return world.peep(killer)->job == Peep::Job::kAttack; }, 600) >= 0, "a victim");
        const int gor = scene(prison, "gor", {10, 12});
        check(prison.until(
                  [&] {
                      return world.peep(gor) && world.peep(gor)->job == Peep::Job::kAttack &&
                             world.peep(gor)->target == killer;
                  },
                  900) >= 0,
              "a loyal gor comes to help");
    }
}
