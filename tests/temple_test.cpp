// The Star Temple: hired zedem monks build it, put up its stones and bless until somebody becomes a penitent, and
// twelve penitents on twelve stones ascend (docs/mechanik.md, "Star Temple").
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include <re/test.h>

#include "gfx/bmp.h"
#include "gfx/layout.h"
#include "station_play.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

template <class Done>
bool until(World& world, int rounds, Done done) {
    for (int i = 0; i < rounds && !done(); ++i) world.step();
    return done();
}

int of_race(const World& world, const char* race) {
    return static_cast<int>(
        std::count_if(world.peeps().begin(), world.peeps().end(), [&](const Peep& p) { return p.race == race; }));
}

void guest(World& world, const char* race, bool resident, Need need = kSoul, int value = kNeedMost) {
    Guest who;
    who.race = race, who.resident = resident;
    who.needs.fill(kNeedMost);
    who.needs[need] = value;
    who.at = {{world.span(Deck::kSub).first_cell() + 14, 20}};
    world.add_peep(who);
}

// A picture of the temple as the game shows it, into the folder STARTOPIA_SHOTS names.
void shot(const std::string& game_dir, StationPlay& driven, const char* name) {
    const char* folder = std::getenv("STARTOPIA_SHOTS");
    if (!folder) return;
    // The test steps the world itself; only the run of the game builds the picture anew after that. A loaded copy is
    // new.
    const std::unique_ptr<StationPlay> fresh = StationPlay::load(game_dir + "/app", driven.save());
    StationPlay& play = *fresh;
    play.set_layout(make_layout(640, 480, 0, true, false));
    std::array<float, 2> middle = play.world.temple().wrath_at;
    if (play.world.temple_room() >= 0) {
        const Room& temple = play.world.rooms()[static_cast<size_t>(play.world.temple_room())];
        middle = {temple.at.x + 6.0f, temple.at.y + 6.0f};
    }
    play.deck = Deck::kBio;
    play.camera.use_bio_limits(true);
    play.camera.position = {middle[0] * 256, middle[1] * 256 + 2600, -2600};
    play.camera.pitch = 270;
    Image picture(kSceneWidth, kSceneHeight);
    // Before the first tick of a run the camera would still be the one of the start.
    draw_scene(play.view(play.world.round() / double{World::kRoundsPerSecond} + 0.1, false).triangles, picture);
    check(write_bmp(std::string(folder) + "/" + name + ".bmp", picture), "write the picture");
}

}  // namespace

// Mission 8 gives the player a bio deck; here it starts with twelve hired monks.
RE_TEST_DATA(temple_from_the_first_stone_to_the_ascension) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    play.set_layout(make_layout(640, 480, 0, true, false));
    world.lock(Deck::kBio, false);
    world.energy.stored = 200000;
    check(world.span(Deck::kBio).count > 0, "a bio deck of one's own");
    for (int i = 0; i < 12; ++i) guest(world, "zedem_monk", true);
    check(until(world, 6000, [&] { return world.temple_room() >= 0; }), "the monks build the temple");
    check(world.temple_monks() >= 12, "twelve hired");
    check(until(world, 12000, [&] { return world.temple().stones == 0xFFF; }), "and set up twelve stones");
    for (int i = 0; i < 700; ++i) world.step();  // the last stone has sunk into its place
    shot(game_dir, play, "temple");

    // A visitor who lacks soul prays there, is blessed and, sooner or later, is won over.
    int visitors = 0;
    check(until(world, 30000,
                [&] {
                    if (world.round() % 600 == 0 && visitors < 40) guest(world, "grey", false, kSoul, 1000), ++visitors;
                    return of_race(world, kPenitent) > 0;
                }),
          "a visitor becomes a penitent");
    std::printf("  %d visitors for the first penitent\n", visitors);

    for (int i = of_race(world, kPenitent); i <= kTempleStones; ++i) guest(world, kPenitent, false);
    check(until(world, 12000, [&] { return world.temple().state == 2; }), "twelve kneel and the ritual runs");
    for (int i = 0; i < 30; ++i) world.step();
    shot(game_dir, play, "ascension");
    const int before = of_race(world, kPenitent);
    {
        const std::unique_ptr<StationPlay> loaded = StationPlay::load(game_dir + "/app", play.save());
        const Temple& a = world.temple();
        const Temple& b = loaded->world.temple();
        check(a.stones == b.stones && a.state == b.state && a.progress == b.progress && a.height == b.height &&
                  loaded->world.temple_room() == world.temple_room() &&
                  of_race(loaded->world, kPenitent) == of_race(world, kPenitent) &&
                  loaded->world.temple_monks() == world.temple_monks() &&
                  loaded->world.converted() == world.converted(),
              "a saved game keeps temple, monks and penitents");
        for (int i = 0; i < 400; ++i) world.step(), loaded->world.step();
        check(loaded->world.ascensions() == world.ascensions(), "and goes on alike");
    }
    check(until(world, 600, [&] { return world.ascensions() == 1; }), "the ascension counts");
    check(of_race(world, kPenitent) == before - kTempleStones, "the twelve are gone, the thirteenth stays");
    const auto script = [&](const char* name) { return play.script.read(world, name); };
    check(script("temple_count") == 1 && script("residentmonkscount") >= 12 && script("num_ascensions") == 1 &&
              script("penance_suit_count") == of_race(world, kPenitent) && script("num_suited") == world.converted() &&
              world.converted() > 0,
          "and the mission script reads it all");
}

// The cloud of fire stands over the place for 150 rounds, and the temple comes down out of it in the last 128.
RE_TEST_DATA(the_temple_comes_down_out_of_the_wrath_of_zedem) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    play.set_layout(make_layout(640, 480, 0, true, false));
    world.lock(Deck::kBio, false);
    world.energy.stored = 200000;
    for (int i = 0; i < 12; ++i) guest(world, "zedem_monk", true);
    check(until(world, 6000, [&] { return world.temple().wrath > 0; }), "a monk calls down the wrath");
    check(world.temple_room() < 0, "no temple yet");
    until(world, 15, [] { return false; });
    shot(game_dir, play, "wrath");
    check(until(world, 100, [&] { return world.temple_room() >= 0; }), "then the temple is there");
    check(world.temple().descent > 1000 && world.temple().wrath > 0, "high up in the fire");
    until(world, 40, [] { return false; });
    shot(game_dir, play, "coming_down");
    check(until(world, 200, [&] { return world.temple().wrath == 0; }), "the fire goes out");
    check(world.temple().descent == 0, "as the temple has landed");
    shot(game_dir, play, "landed");
}

// Mission 8 is lost to whoever is faster. The opponent gets two visitors for each penitent of the player (its script),
// so this player wins penitents and never hires the monks its own ritual needs. It is kept in energy: without any and
// without a collector a station is lost long before.
RE_TEST_DATA(the_opponent_of_mission_8_performs_the_ritual_first) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    for (int i = 0, penitents = 0; i < 80000 && play.script.result() == MissionRun::Result::kRunning; ++i) {
        if (i % 1000 == 999 && penitents < 40) guest(world, kPenitent, false), ++penitents;
        world.energy.stored = std::max(world.energy.stored, 1000);
        world.step(), play.script.step(world);
    }
    std::printf("  lost in round %d\n", world.round());
    check(play.script.result() == MissionRun::Result::kLost, "the mission is lost");
    check(play.script.result_key() == "lev07_lose01", "to the opponent's ritual: " + play.script.result_key());
}

// The memau of mission 8 eats what lies about. The scripts count it by its name, not as vermin.
RE_TEST_DATA(a_memau_eats_litter) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    Guest who;
    who.race = "memau";
    world.add_peep(who);
    check(world.vermin().size() == 1 && world.vermin()[0].memau, "it is there");
    const Vermin first = world.vermin()[0];
    world.drop_litter(first.deck, first.x, first.y);
    check(until(world, 600, [&] { return world.litter().empty(); }), "the litter is gone");
    check(world.vermin().size() == 1 && world.vermin()[0].eaten == 1, "into the memau");
    check(play.script.read(world, "memau_count") == 1 && play.script.read(world, "vermin_count") == 0, "counted");
}
