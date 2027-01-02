// The sandbox: every rule of its settings page changes something a game can see (docs/mechanik-modi.md, "Sandbox").
#include <algorithm>
#include <set>
#include <string>

#include <re/test.h>

#include "shots.h"
#include "station_play.h"
#include "world/class_data.h"
#include "world/computer.h"
#include "world/save.h"
#include "world/script.h"

using namespace startopia;
using re::test::check;

namespace {

constexpr int kHour = 60 * 60 * World::kRoundsPerSecond;

void open_port(World& world) {
    if (world.count("port")) return;
    const RoomPlacement port{"port", world.span(Deck::kSub).first_cell() + 9, 24};
    world.add_room(port, room_footprint(port));
}

SandboxSettings rules(int row, int choice, bool on = true) {
    SandboxSettings out;
    out.choice[static_cast<size_t>(row)] = static_cast<uint8_t>(choice);
    out.on[static_cast<size_t>(row)] = on;
    return out;
}

// A sandbox game with a finished collector: without one the station has no energy and is lost.
struct Game {
    Game(const std::string& dir, const SandboxSettings& settings)
        : start(with_collector(load_mission(dir, kSandboxMission, settings.options()))),
          world(dir, kSandboxMission, start),
          script(dir, kSandboxMission, settings.options()) {}

    static MissionStart with_collector(MissionStart start) {
        start.portables.clear();
        start.rooms.push_back({"collector", 4, 8, Deck::kSub, 0});
        return start;
    }
    // The script alone, on a station that does not move on.
    void settle() {
        for (int i = 0; i < 4; ++i) script.step(world);
    }
    // On to a round: only the last rounds are read by the script, whose dates are turns of the world's clock.
    void run(int rounds) {
        if (!world.round()) script.step(world);  // the autorun blocks set the first dates
        while (world.round() < rounds - 4) world.step();
        while (world.round() < rounds && script.result() == MissionRun::Result::kRunning) {
            world.step();
            script.step(world);
        }
    }

    const MissionStart start;
    World world;
    MissionRun script;
};

}  // namespace

RE_TEST_DATA(sandbox_energy_and_difficulty) {
    const std::string dir = game_dir + "/app";
    constexpr int kEnergy[] = {200000, 100000, 50000};
    for (int choice = 0; choice < 3; ++choice) {
        Game game(dir, rules(kRowEnergy, choice));
        check(game.start.collector_holds == kEnergy[choice], "what a collector holds");
        game.settle();
        check(game.world.energy.stored == kEnergy[choice], "the start energy, once a collector stands");
    }

    const auto data = [&](const SandboxSettings& settings) {
        const MissionStart start = load_mission(dir, kSandboxMission, settings.options());
        return load_class_data(dir, kSandboxMission, start.loads);
    };
    const auto costs = [](const ClassData& d) {
        std::string out;
        for (const auto& [name, v] : d.classes)
            out += name + " " + std::to_string(v.cost_to_build) + " " + std::to_string(v.running_cost_per_square) +
                   " " + std::to_string(v.cost_to_buy_furniture) + " " + std::to_string(v.recycle_value) + "\n";
        for (const auto& [name, v] : d.tuning) out += name + " " + v + "\n";
        return out;
    };
    const ClassData usual = data({});
    for (const int choice : {0, 2}) {
        check(costs(data(rules(kRowEconomy, choice))) != costs(usual), "the economy changes what things cost");
        check(data(rules(kRowVisitors, choice)).moods != usual.moods, "visitors are easier or harder to please");
        check(data(rules(kRowResidents, choice)).moods != usual.moods, "residents too");
    }
}

RE_TEST_DATA(sandbox_research_speed) {
    const std::string dir = game_dir + "/app";
    for (const int choice : {1, 3}) {
        Game game(dir, rules(kRowResearch, choice));
        game.settle();
        check(game.world.knows("@sick_bay") == (choice == 3), "everything is known from the start only with Instant");
    }
    // Slow, Moderate and Fast: the same scientist at the same bench needs about twice, once and half the rounds.
    const auto rounds = [&](int choice) {
        Game game(dir, rules(kRowResearch, choice));
        World& world = game.world;
        const RoomPlacement lab{"laboratory",
                                1,
                                2,
                                Deck::kSub,
                                0,
                                8,
                                5,
                                {{"door", 6, 2, 0}, {"analysis_bin", 1, 6, 2}, {"workstation", 5, 6, 2}}};
        world.add_room(lab, room_footprint(lab));
        world.energy.stored = 50000;
        PortablePlacement food;
        food.type = "food_supply_crate";
        world.buffer.push_back(food);
        check(world.put_down(0, Deck::kSub, 2, 3), "the analyser takes the food");
        Guest scientist;
        scientist.race = "turakken", scientist.resident = true, scientist.talent = {5, 5, 5};
        world.admit(scientist);
        while (!world.knows("@vendor") && world.round() < 60000) world.step();
        check(world.knows("@vendor"), "discovered");
        return world.round();
    };
    const int slow = rounds(0), moderate = rounds(1), fast = rounds(2);
    std::printf("research: slow %d, moderate %d, fast %d rounds\n", slow, moderate, fast);
    check(slow > moderate && moderate > fast, "Research Speed");
}

RE_TEST_DATA(sandbox_events) {
    const std::string dir = game_dir + "/app";
    // The first flare, meteor and quake are at the same time whatever the rule; when the next is due is the rule's.
    struct Event {
        int row;
        const char* variable;
        int first;  // the round it is read in, shortly after the first one
    };
    for (const Event& event : {Event{kRowFlares, "flareevent", 2600}, Event{kRowMeteors, "meteorevent", 6500},
                               Event{kRowQuakes, "starquake", 12600}}) {
        const auto next_due = [&](int choice) {
            Game game(dir, rules(event.row, choice));
            game.run(event.first);
            check(game.world.round() == event.first, "the game goes on");
            return game.script.variable(event.variable);
        };
        const std::string name = sandbox_row(event.row).option;
        const int never = next_due(0), rare = next_due(1), average = next_due(2), frequent = next_due(3);
        std::printf("%s: never %d, rare %d, average %d, frequent %d\n", name.c_str(), never, rare, average, frequent);
        check(never < event.first * 4, name + ": never");  // the script's first date stays behind
        check(rare > average && average > frequent && frequent > event.first * 4, name + ": rare, average, frequent");
    }
    // Saboteurs and assassins need no computer player, unlike the spies of the enemy.
    const auto agents = [&](int choice) {
        Game game(dir, rules(kRowSpies, choice));
        game.run(13000);
        open_port(game.world);
        game.world.step();
        const std::vector<Peep>& peeps = game.world.peeps();
        return std::count_if(peeps.begin(), peeps.end(), [](const Peep& p) { return p.spy != Peep::kNoSpy; });
    };
    check(agents(0) == 0 && agents(2) > 0, "Spies");
}

RE_TEST_DATA(sandbox_goals) {
    const std::string dir = game_dir + "/app";
    const auto won = [](Game& game) {
        game.settle();
        return game.script.result() == MissionRun::Result::kWon;
    };
    {
        Game game(dir, rules(kRowWinEnergy, 0));  // 200000
        check(!won(game), "not yet");
        game.world.energy.stored = 200000;
        check(won(game), "Win Energy");
    }
    {
        Game game(dir, rules(kRowWinTerritory, 0));  // 4 segment decks
        check(!won(game), "three decks of one segment");
        game.world.offer_segment(1);
        check(game.world.open_segment(Deck::kSub, 1) && won(game), "Win Territory");
    }
    {
        Game game(dir, rules(kRowWinResearch, 1));  // 2 discoveries
        game.world.discover("@sick_bay");
        check(!won(game), "one discovery");
        game.world.discover("@vendor");
        check(won(game), "Win Research");
    }
    {
        Game game(dir, rules(kRowWinScore, 0));  // 200000
        check(!won(game), "no score yet");
        for (int i = 0; i < 10; ++i) game.world.discover("@thing" + std::to_string(i));
        check(won(game), "Win Score");
    }
    for (const int criteria : {0, 1}) {  // all, one of them
        SandboxSettings two = rules(kRowWinEnergy, 0);
        two.on[kRowWinResearch] = true;  // 33 discoveries
        two.choice[kRowWinCriteria] = static_cast<uint8_t>(criteria);
        Game game(dir, two);
        game.settle();
        game.world.energy.stored = 200000;
        check(won(game) == (criteria == 1), "Conditions Needed to Win");
    }
    constexpr int kHalfAnHour = 30 * 360;
    for (const bool limited : {true, false}) {
        Game game(dir, rules(kRowTimeLimit, 0, limited));
        game.run(kHalfAnHour - 1);
        check(game.script.result() == MissionRun::Result::kRunning, "still time");
        game.run(kHalfAnHour);
        check((game.script.result() == MissionRun::Result::kWon) == limited, "Time Limit");
        if (limited)
            check(game.script.result_key() == "patch1_timeupwin" &&
                      game.script.final_score() == game.script.score(game.world),
                  "with the score");
    }
}

RE_TEST_DATA(sandbox_rules_are_saved) {
    SandboxSettings chosen = rules(kRowEnergy, 2);
    chosen.on[kRowWinEnergy] = true;
    chosen.choice[kRowAis] = 1;
    StationPlay play(game_dir + "/app", kSandboxMission, false, "English", 1u, chosen);
    check(play.script.option("opt_winenergy") == 600000 && play.start.collector_holds == 50000, "as chosen");
    for (int i = 0; i < 300; ++i) play.world.step(), play.script.step(play.world);
    check(play.world.cargo("hard_plan_crate", "collector") == 1, "the crates of the start");
    std::set<std::pair<int, int>> cells;
    for (const PortablePlacement& crate : play.world.portables) cells.insert({crate.x, crate.y});
    check(cells.size() == play.world.portables.size(), "each on a cell of its own");
    const Bytes file = play.save();
    const auto again = StationPlay::load(game_dir + "/app", file);
    check(again->save().size() == file.size(), "nothing lost");
    check(again->script.opponents().size() == 1 && again->script.opponents()[0]->station().energy.stored ==
                                                       play.script.opponents()[0]->station().energy.stored,
          "the computer player as well");
    // STARTOPIA_SHOTS=<folder> writes the picture of the running game.
    if (shots_folder()) {
        again->set_layout(Layout());
        while (again->script.shown()) again->script.tick(again->world);  // the messages of the start, read
        const Frame frame = again->view(60, true);
        Image picture(kScreenWidth, kScreenHeight);
        compose(frame, picture);
        keep_shot("running", picture);
    }
    check(again->script.option("opt_winenergy") == 600000 && again->start.collector_holds == 50000 &&
              again->sandbox.choice == chosen.choice && again->sandbox.on == chosen.on,
          "and as saved");
}

RE_TEST_DATA(sandbox_computer_players) {
    const std::string dir = game_dir + "/app";
    for (const int count : {0, 1, 2, 3}) {
        Game game(dir, rules(kRowAis, count));
        check(static_cast<int>(game.script.opponents().size()) == count, "Number of Computer Players");
    }
    // An hour of game time without a word from the player, at peace.
    SandboxSettings peace = rules(kRowAis, 1);
    peace.on[kRowWar] = false;
    Game game(dir, peace);
    for (int i = 0; i < kHour; ++i) {
        game.world.step();
        game.script.step(game.world);
    }
    const World& theirs = game.script.opponents()[0]->station();
    std::printf("computer player after an hour: %zu rooms, %zu people, %d segments, %d energy\n", theirs.rooms().size(),
                theirs.peeps().size(), theirs.segments(), theirs.energy.stored);
    check(theirs.standing("collector") >= 1, "it has a collector");
    check(theirs.rooms().size() > 6, "it builds");
    check(theirs.scutter_count() > 0 && !theirs.peeps().empty(), "it has droids and people");
    check(game.world.segments() == 1, "and leaves the player's station alone");
}

// The exe, 0x4CC9F0: a computer player marks plants long before they are full, the sooner the poorer it is.
RE_TEST_DATA(sandbox_computer_player_marks_young_plants) {
    Game game(game_dir + "/app", rules(kRowAis, 1));
    World& theirs = game.script.opponents()[0]->station();
    theirs.lock(Deck::kBio, false);
    for (int x = theirs.span(Deck::kBio).first_cell(); x < theirs.span(Deck::kBio).end_cell(); x += 2)
        for (int y = 2; y <= 30; y += 2)
            for (int type = 0; type < kPlantTypes; ++type)
                if (theirs.plant_growth(type, x, y) > 0 && theirs.sow(type, x, y)) break;
    check(theirs.plants().size() > 4, "sown");
    bool marked = false;
    for (int i = 0; i < kHour && !marked; ++i) {
        theirs.energy.stored = 0;
        game.world.step();
        game.script.step(game.world);
        marked = std::any_of(theirs.plants().begin(), theirs.plants().end(),
                             [](const Plant& p) { return p.harvest && p.size < p.full; });
    }
    check(marked, "a plant that is still growing is marked");
}

// The helpers of a computer player (missions/00/AIfacilityhelp00.txt, AIpeephelp00.txt) count love chairs, star motels
// and labs. Its script runs alone here, without the computer that would build rooms of its own.
RE_TEST_DATA(sandbox_computer_player_helpers_count_what_it_has) {
    Game game(game_dir + "/app", rules(kRowAis, 1));
    MissionRun& helpers = *game.script.opponents()[0];
    World& theirs = helpers.station();
    theirs.lock(Deck::kMid, false);
    const auto put = [&](const std::string& type, Deck deck, int chairs = 1) {
        std::optional<RoomPlacement> room = room_plan(theirs, type, deck);
        check(room.has_value(), "room for " + type);
        for (int i = 1; i < chairs; ++i) room->fittings.push_back({"love_chair", room->x + i, room->y + 1, 0});
        theirs.add_room(*room, room_footprint(*room));
    };
    const auto read = [&](const char* name) { return helpers.read(theirs, engine_name(name)); };
    put("love_nest", Deck::kMid, 3);
    put("hotel_one", Deck::kMid);
    put("laboratory", Deck::kSub);
    check(read("love_chair_count") == 3, "love chairs");
    check(read("one_star_hotel_count") == 1, "the star motel");
    // The exe registers no "Lab_Count" either (0x4F4370): a variable nobody sets, so its script hires no Turakken.
    check(read("laboratory_count") == 1 && read("lab_count") == 0, "the lab");

    // The script waits for turn 20000 and a droid of its own.
    while (helpers.read(theirs, "turn") <= 20000) theirs.step();
    if (!theirs.scutter_count()) {
        theirs.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
        check(theirs.unpack(theirs.buffer.size() - 1, theirs.span(Deck::kSub).first_cell() + 2, 16, Deck::kSub, 0),
              "a droid");
    }
    const auto ordered = [&](int minutes) {
        for (int i = 0; i < minutes * 60 * World::kRoundsPerSecond; ++i) {
            theirs.step();
            theirs.energy.stored = 100000;
            helpers.step(theirs);
        }
        return theirs.cargo("furniture_plan_crate", "love_chair");
    };
    check(ordered(1) == 0, "three chairs for one love nest: none ordered");
    put("love_nest", Deck::kMid);
    put("love_nest", Deck::kMid);
    check(ordered(5) == 1, "five for three nests: one more, once");
}

RE_TEST_DATA(sandbox_war_takes_the_idle_player) {
    const std::string dir = game_dir + "/app";
    Game game(dir, rules(kRowAis, 1));
    // Its sub deck is taken up to the player's, bulkhead by bulkhead: by itself it only does that as it runs out of
    // room there.
    World& theirs = game.script.opponents()[0]->station();
    theirs.energy.stored += 16 * theirs.segment_price();
    while (game.world.round() < kHour && game.script.result() == MissionRun::Result::kRunning) {
        theirs.open_segment(Deck::kSub, theirs.span(Deck::kSub).first - 1);
        game.world.step();
        game.script.step(game.world);
    }
    std::printf("the player, doing nothing, has lost in round %d\n", game.world.round());
    check(game.script.result() == MissionRun::Result::kLost && !game.world.span(Deck::kSub).count,
          "its station is taken");
    // Nothing is left to play, and that must not bring the engine down.
    for (int i = 0; i < 600; ++i) {
        game.world.step();
        game.script.step(game.world);
    }
}

RE_TEST_DATA(sandbox_war) {
    const std::string dir = game_dir + "/app";
    for (const bool allowed : {false, true}) {
        SandboxSettings settings = rules(kRowAis, 1);
        settings.on[kRowWar] = allowed;
        settings.choice[kRowSpies] = 2;
        Game game(dir, settings);
        game.settle();
        World& other = game.script.opponents()[0]->station();
        open_port(game.world);
        open_port(other);
        const auto spies = [](const World& world) {
            return std::count_if(world.peeps().begin(), world.peeps().end(),
                                 [](const Peep& p) { return p.spy != Peep::kNoSpy; });
        };
        check(game.script.read(game.world, "enemy_count") == 0, "at peace");
        game.script.trigger(game.world, ":spies103");  // the script's "place_peep spy saboteur enemies"
        other.step();
        game.world.step();
        check(spies(other) == 0 && spies(game.world) == 0, "nobody to send a spy to");
        game.script.set_foe(game.world, 1, true);
        check(game.script.read(game.world, "enemy_count") == (allowed ? 1 : 0), "Allow War Between Players");
        game.script.trigger(game.world, ":spies103");
        other.step();
        game.world.step();
        check(spies(other) == (allowed ? 1 : 0), "the spy goes into the enemy's station");
        check(spies(game.world) == 0, "and not into our own");
    }
}

RE_TEST_DATA(sandbox_time_limit_with_others) {
    const std::string dir = game_dir + "/app";
    for (const bool richer : {false, true}) {
        SandboxSettings settings = rules(kRowTimeLimit, 0);
        settings.choice[kRowAis] = 1;
        Game game(dir, settings);
        game.script.step(game.world);  // the autorun blocks
        while (game.world.round() < 30 * 360 - 1) game.world.step();
        World& theirs = game.script.opponents()[0]->station();
        theirs.energy.stored = richer ? 1000000 : 0;
        game.world.energy.stored = richer ? 0 : 1000000;
        game.world.step();
        game.script.step(game.world);
        check(game.script.result() == (richer ? MissionRun::Result::kLost : MissionRun::Result::kWon),
              "the best score wins");
        check(game.script.result_key() == (richer ? "patch1_timeuplose" : "patch1_timeupwin"), "and says so");
    }
}
