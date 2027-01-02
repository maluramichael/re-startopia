// Meteor showers, starquakes and spies: what they do to a station (docs/engine/missions.md, "Events"), once called
// directly and once by the scripts of a sandbox game with its rules.
#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <re/test.h>

#include "core/archive.h"
#include "station_play.h"
#include "world/mission_run.h"
#include "world/sandbox.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

constexpr int kMinute = 60 * World::kRoundsPerSecond;

// The sandbox with a collector and what a test puts there.
struct Site {
    explicit Site(const std::string& game_dir, const SandboxSettings& settings = {})
        : dir(game_dir + "/app"),
          start(bare(dir, settings)),
          world(dir, kSandboxMission, start),
          script(dir, kSandboxMission, settings.options()) {
        add({"collector", 1, 20});
    }
    static MissionStart bare(const std::string& dir, const SandboxSettings& settings) {
        MissionStart start = load_mission(dir, kSandboxMission, settings.options());
        start.rooms.clear(), start.portables.clear();
        return start;
    }
    void add(const RoomPlacement& room) { world.add_room(room, room_footprint(room)); }
    void open_next_segment() {
        const int next = world.span(Deck::kSub).end();
        world.offer_segment(next);
        for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio}) {
            world.energy.stored += world.segment_price();  // the sandbox charges for it
            check(world.open_segment(deck, next), "the next segment");
        }
        run(400);  // until the bulkhead is open
    }
    void run(int rounds) {
        for (int i = 0; i < rounds; ++i) world.step();
    }
    int add_peep(const char* race, int x, int y) {
        Guest guest;
        guest.race = race, guest.resident = true, guest.at = {{x, y}};
        world.add_peep(guest);
        return world.peeps().back().number;
    }
    int wear() const {
        int sum = 0;
        for (const Room& room : world.rooms()) sum += room.wear;
        return sum;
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
    MissionRun script;
};

SandboxSettings rules(int row, int choice) {
    SandboxSettings out;
    out.choice[static_cast<size_t>(row)] = static_cast<uint8_t>(choice);
    return out;
}

}  // namespace

// A quake wears rooms, the more the stronger, and nothing else. Only the segment and deck it names are hit.
RE_TEST_DATA(disasters_quake) {
    const auto damage = [&](int strength) {
        Site site(game_dir);
        site.add({"vendor", 10, 4});
        site.world.add_portable({"ore_crate", "", 12, 12, Deck::kSub, 0});
        const std::array<int, kNeeds> before = site.world.peep(site.add_peep("grey", 8, 14))->needs;
        site.world.quake(strength);
        check(site.world.peeps()[0].needs == before && site.world.portables[0].type == "ore_crate",
              "only rooms are hit");
        check(site.world.scared(Deck::kSub, 0) == (strength > 0), "the peeps are frightened");
        return site.wear();
    };
    const int none = damage(0), weak = damage(1), strong = damage(4), all = damage(16);
    std::printf("wear: strength 1 %d, 4 %d, 16 %d\n", weak, strong, all);
    check(!none && weak > 0 && strong > 2 * weak && all > 2 * strong, "by its strength");
    // Every cell once: the collector 48 x 400, the dine-o-mat 9 x 800, twice (BLAST_AMT_QUAKE).
    check(all == 2 * (48 * 400 + 9 * 800), "as the game's numbers say");

    Site site(game_dir);
    site.open_next_segment();
    site.add({"vendor", 20, 4});
    site.world.quake(16, 1);
    check(!site.world.rooms()[0].wear && site.world.rooms()[1].wear > 0, "only that segment");
    const int wear = site.wear();
    site.world.quake(16, std::nullopt, Deck::kMid);
    check(site.wear() == wear, "only that deck");
}

// A room that is worn out fails until a scuzzer has repaired it.
RE_TEST_DATA(disasters_worn_out_room) {
    Site site(game_dir);
    site.add({"vendor", 10, 4});
    site.run(10);
    const Room& vendor = site.world.rooms()[1];
    check(vendor.working() && vendor.wear == 0, "it works");
    for (int i = 0; i < 10; ++i) site.world.quake(16, std::nullopt, std::nullopt);
    check(vendor.wear == kWearMost, "worn out");
    site.run(40);
    check(!vendor.working() && !site.world.rooms()[0].working(), "and out of order, as is the collector");
    site.world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
    check(site.world.unpack(0, 9, 12, Deck::kSub, 0), "a scuzzer");
    int rounds = 0;
    while (!vendor.working() && rounds < 5000) site.run(1), ++rounds;
    std::printf("works again after %d rounds\n", rounds);
    check(vendor.working() && vendor.wear < kWearMost, "repaired");
}

// Meteors: three at a time, eight or nine rounds of flight, and everything around the place they hit is damaged.
RE_TEST_DATA(disasters_meteors) {
    Site site(game_dir);
    World& world = site.world;
    for (int y = 1; y < 31; y += 2)
        for (int x = 1; x < 15; x += 2)
            if (world.free_cell(Deck::kSub, x, y)) world.add_portable({"ore_crate", "", x, y, Deck::kSub, 0});
    const size_t crates = world.portables.size();
    const int peep = site.add_peep("grey", 8, 15);
    const int worth = world.recycle_value(world.portables[0]);
    world.meteor_shower(Deck::kBio, 0, 25);
    world.meteor_shower(Deck::kSub, 1, 25);  // not the player's
    site.run(200);
    check(!site.wear() && world.cargo("ore_crate") == static_cast<int>(crates), "the sub deck is not the bio deck");

    world.meteor_shower(Deck::kSub, 0, 4);
    const int started = world.round() + 1;
    std::vector<int> hits;
    for (int i = 0; i < 60; ++i) {
        site.run(1);
        for (const Blast& b : world.blasts())
            if (b.round == world.round()) check(b.meteor, "no bomb"), hits.push_back(b.round - started);
    }
    check(hits.size() == 4, "each hits once");
    check(hits[0] >= 8 && hits[2] <= 9 && hits[3] >= 16 && hits[3] <= 18, "three in the air, then the fourth");
    const int spoiled = world.cargo("damaged_goods_crate");
    std::printf("4 meteors: %d of %zu crates\n", spoiled, crates);
    check(spoiled > 0 && spoiled + world.cargo("ore_crate") == static_cast<int>(crates), "crates are damaged goods");
    for (const PortablePlacement& p : world.portables)
        if (p.type == "damaged_goods_crate") check(world.recycle_value(p) == worth / 4, "worth a quarter");

    world.lock(Deck::kMid, true);  // else the grey takes the lift and gets away
    world.meteor_shower(Deck::kSub, 0, 60);
    site.run(400);
    check(world.rooms()[0].wear == kWearMost && !world.rooms()[0].working(), "the collector is a wreck");
    const Peep* const hurt = world.peep(peep);
    check(!hurt || hurt->needs[kBody] < kNeedMost / 2, "who stood there is hurt or dead");
}

// The evacuated segment empties and stays empty for the time named: into the next segment, or over the lift to the
// deck above where that one is calmer.
RE_TEST_DATA(disasters_evacuation) {
    Site site(game_dir);
    World& world = site.world;
    site.open_next_segment();
    for (int i = 0; i < 6; ++i) site.add_peep("grey", 8 + i % 3, 4 + 3 * i);
    const auto on = [&](Deck deck, int segment) {
        return std::count_if(world.peeps().begin(), world.peeps().end(),
                             [&](const Peep& p) { return p.deck == deck && segment_of(p.x) == segment; });
    };
    const auto all_on = [&](Deck deck, int segment) {
        int rounds = 0;
        while (on(deck, segment) < 6 && rounds < kMinute) site.run(1), ++rounds;
        std::printf("all there after %d rounds\n", rounds);
        return on(deck, segment) == 6;
    };
    check(on(Deck::kSub, 0) == 6, "all in the first segment");
    world.evacuate(Deck::kSub, 0, 0);
    check(!world.scared(Deck::kSub, 0), "no time, no evacuation");
    // The deck above first, so that next door is the calmest way.
    world.evacuate(Deck::kMid, 0, 240);
    world.evacuate(Deck::kSub, 0, 240);
    check(all_on(Deck::kSub, 1), "everybody has gone next door");
    check(world.scared(Deck::kSub, 0) && !world.scared(Deck::kSub, 1), "it is still dangerous there");
    // Now both neighbours are dangerous or not the player's: up.
    world.evacuate(Deck::kSub, 1, 120);
    check(all_on(Deck::kMid, 1), "everybody has gone up");
    site.run(kMinute / 2);
    check(on(Deck::kMid, 1) == 6, "and stays there while it is dangerous below");
    site.run(4 * kMinute);
    check(!world.scared(Deck::kSub, 0) && !world.scared(Deck::kSub, 1), "all clear");
}

// With a calm deck above as well as a calm segment next door, up is what the exe asks for first.
RE_TEST_DATA(disasters_flee_up) {
    Site site(game_dir);
    World& world = site.world;
    site.open_next_segment();
    const int number = site.add_peep("grey", 8, 15);
    world.evacuate(Deck::kSub, 0, 60);
    int rounds = 0;
    while (world.peep(number)->deck == Deck::kSub && rounds < kMinute) site.run(1), ++rounds;
    check(world.peep(number)->deck == Deck::kMid && segment_of(world.peep(number)->x) == 0, "over the lift");
}

// Who runs away runs, and who cannot get away cowers where it stands.
RE_TEST_DATA(disasters_takes) {
    const auto takes = [&](bool way_out) {
        Site site(game_dir);
        World& world = site.world;
        world.lock(Deck::kMid, !way_out);
        const int number = site.add_peep("grey", 8, 15);
        site.run(1);
        world.evacuate(Deck::kSub, 0, 60);
        std::set<std::string> seen;
        for (int i = 0; i < kMinute / 2; ++i) {
            site.run(1);
            if (!world.scared(world.peep(number)->deck, 0)) break;
            for (const Figure& f : figures(world, 0.5f))
                if (f.model == Figure::kGrey) seen.insert(f.take);
        }
        return seen;
    };
    check(takes(true).count("run") == 1, "it runs for the lift");
    const std::set<std::string> caught = takes(false);
    check(caught.count("loopingcower") == 1 && !caught.count("run"), "nowhere to go: it cowers");
}

// What is seen and heard of a shower over the bio deck in view, and of a quake.
RE_TEST_DATA(disasters_sky_and_sound) {
    for (const char* file : {"system/starquake.TFA", "system/meteor1.TFA", "explomulti2.TFA"})
        check(std::ifstream(game_dir + "/app/data/sfx/hi/sfx/" + file).good(), std::string("there is ") + file);
    StationPlay play(game_dir + "/app", 1);
    play.set_layout(make_layout(640, 480, 0, true, false));
    World& world = play.world;
    world.lock(Deck::kBio, false);
    play.deck = Deck::kBio;
    play.camera.use_bio_limits(true);
    play.camera.position = {2048, 6500, -2800};
    play.camera.pitch = 250;
    const auto round = [&] { world.step(), play.feel_round(); };
    const auto drawn = [&] { return play.view(world.round() / 6.0, false).triangles.size(); };
    round();
    const size_t quiet = drawn();
    check(play.meteor_volume() == 0 && play.quake_volume() == 0, "quiet");

    world.meteor_shower(Deck::kBio, 0, 3);
    round();
    const std::vector<Rock> rocks = world.rocks(Deck::kBio, 0);
    check(rocks.size() == 3 && world.rocks(Deck::kSub, 0).empty(), "three in the air, over that deck only");
    check(rocks[0].at.z < 0 && world.rocks(Deck::kBio, 0.5f)[0].at.z > rocks[0].at.z, "coming down within the round");
    check(play.meteor_volume() > 0, "heard while they fall");
    size_t most = 0, thrown = 0;
    bool boom = false;
    for (int i = 0; i < 40; ++i) {
        most = std::max(most, drawn());
        round();
        thrown = std::max(thrown, world.impacts().size());
        for (const std::string& sound : play.take_sounds()) boom |= sound.find("explomulti2") != std::string::npos;
    }
    check(most > quiet + 500, "they are seen in the sky");
    check(thrown > 0 && world.impacts().empty(), "and throw something up where they come down");
    check(boom && play.meteor_volume() == 0, "they go off, and it is quiet again");

    world.quake(8);
    play.feel_round();
    check(play.quake_volume() > 0 && play.quake_volume() <= 1, "a quake is heard as loud as it shakes");
}

// On the bio deck a meteor leaves a crater, and the trees around its hit are gone.
RE_TEST_DATA(disasters_craters) {
    Site site(game_dir);
    World& world = site.world;
    for (int y = 0; y < kSegmentCellsAcross; y += 2)
        for (int x = 0; x < kSegmentCellsAlong; x += 2) world.sow((x + y) / 2 % kPlantTypes, x, y);
    const size_t sown = world.plants().size();
    check(sown > 100, "a wood: " + std::to_string(sown));
    const auto heights = [&] {
        std::vector<int> out;
        for (int y = 0; y < kLandRows; ++y)
            for (int x = 0; x < kLandColumns; ++x) out.push_back(world.land().at(x, y).height);
        return out;
    };
    const std::vector<int> before = heights();
    world.meteor_shower(Deck::kBio, 0, 5);
    site.run(30);
    const std::vector<int> after = heights();
    int lower = 0, higher = 0, deepest = 0;
    for (size_t i = 0; i < before.size(); ++i) {
        lower += after[i]<before[i], higher += after[i]> before[i];
        deepest = std::max(deepest, before[i] - after[i]);
    }
    std::printf("5 meteors: %d spots lower, up to %d, %zu of %zu trees gone\n", lower, deepest,
                sown - world.plants().size(), sown);
    check(lower > 20 && !higher && deepest >= 500, "craters, and nothing has risen");
    check(world.plants().size() < sown && !world.burnt().empty(), "trees are gone, with their light");
    site.run(kBurntRounds);
    check(world.burnt().empty(), "which does not stay");
}

// All of it goes through a saved game in the middle of a shower, and both go on alike.
RE_TEST_DATA(disasters_saved) {
    Site site(game_dir), other(game_dir);
    for (int i = 0; i < 4; ++i) site.add_peep("grey", 8, 4 + 3 * i);
    site.world.quake(4);
    site.world.evacuate(Deck::kSub, 0, 30);
    site.world.meteor_shower(Deck::kSub, 0, 25);
    site.run(12);
    const Bytes saved = site.state();
    Reader in(saved);
    Archive a(in);
    other.world.archive(a);
    check(in.done() && other.state() == saved, "loaded it is the same");
    for (int i = 0; i < 300; ++i) site.run(1), other.run(1);
    check(other.state() == site.state(), "and goes on alike");
}

// The rules of the sandbox: with "Never" the station stays whole, else its scripts let the damage happen.
RE_TEST_DATA(disasters_sandbox_rules) {
    // Quakes, meteors and spies by these choices, until something is damaged: {round, wear}.
    const auto play = [&](std::array<int, 3> choice, int rounds) {
        SandboxSettings settings = rules(kRowQuakes, choice[0]);
        settings.choice[kRowMeteors] = static_cast<uint8_t>(choice[1]);
        settings.choice[kRowSpies] = static_cast<uint8_t>(choice[2]);
        Site site(game_dir, settings);
        // A target that visitors coming through the port cannot wear out through ordinary use.
        site.add({"collector_node", 10, 4});
        site.add({"port", 9, 24});
        // Each shower goes to any of the 16 segments, so the player has four. Nothing can be built on the bio deck
        // yet, but it can be hit.
        for (int i = 0; i < 3; ++i) site.open_next_segment();
        for (int y = 1; y < 29; y += 4)
            for (int x = 1; x < site.world.span(Deck::kSub).end_cell() - 3; x += 4)
                site.add({"collector_node", x, y, Deck::kBio, 0});
        site.script.step(site.world);
        while (site.world.round() < rounds && !site.wear()) {
            // Only agents need to arrive. The script keeps setting the visitor intervals.
            for (const char* race : kRaces) site.world.set_arrivals(race, 0, 0);
            site.world.step();
            site.script.step(site.world);
        }
        return std::array<int, 2>{site.world.round(), site.wear()};
    };
    constexpr int kFrequent = 3, kLong = 60000;
    const std::array<int, 2> quake = play({kFrequent, 0, 0}, kLong), meteor = play({0, kFrequent, 0}, kLong),
                             bomb = play({0, 0, kFrequent}, kLong);
    std::printf("quake: round %d, wear %d; meteor: round %d, wear %d; bomb: round %d, wear %d\n", quake[0], quake[1],
                meteor[0], meteor[1], bomb[0], bomb[1]);
    check(quake[1] > 0, "a starquake damages the station");
    check(meteor[1] > 0, "meteors damage the bio deck");
    check(bomb[1] > 0, "a saboteur's bomb damages the station");
    const int longest = std::max({quake[0], meteor[0], bomb[0]});
    const std::array<int, 2> never = play({0, 0, 0}, longest);
    check(never[0] == longest && !never[1], "Never leaves the station whole");
}

// The spies the sandbox sends lay bombs and shoot, and the player's security catches them.
RE_TEST_DATA(disasters_sandbox_spies) {
    SandboxSettings settings = rules(kRowQuakes, 0);
    settings.choice[kRowMeteors] = 0;
    settings.choice[kRowSpies] = 3;
    Site site(game_dir, settings);
    World& world = site.world;
    world.energy.stored = 50000;
    site.open_next_segment();
    site.add({"port", 9, 24});
    const std::optional<RoomPlacement> brig = brig_plan(world, 2);
    check(brig.has_value(), "a place for the brig");
    site.add(*brig);
    RoomPlacement control{"securitycontrol", 0, 0};
    bool found = false;
    for (control.y = 1; control.y < 24 && !found; ++control.y)
        for (control.x = 17; control.x < 31 && !found; ++control.x)
            if (world.can_place(control)) site.add(control), found = true;
    check(found, "a place for the security control");
    for (int i = 0; i < 2; ++i) {
        Guest guard;
        guard.race = "gor", guard.resident = true, guard.talent = {5, 5, 5};
        world.admit(guard);
    }
    for (int i = 0; i < 3; ++i) site.add_peep("grey", 8, 15 + i);
    for (int n = 0, x = 1; x < 31 && n < 6; ++x)
        if (world.free_cell(Deck::kSub, x, 16)) {
            world.buffer.push_back({"scutter_crate", kPoliceScutter, 0, 0, Deck::kSub, 0});
            check(world.unpack(world.buffer.size() - 1, x, 16, Deck::kSub, 0), "a security scuzzer"), ++n;
        }
    int planted = -1, shot = -1, caught = -1, served = -1;
    std::set<int> spies;
    for (int i = 0; i < 40000 && (planted < 0 || shot < 0 || caught < 0 || served < 0); ++i) {
        world.step(), site.script.step(world);
        for (Peep& p : std::vector<Peep>(world.peeps())) {
            // Nobody leaves or falls ill meanwhile: this is about the spies.
            if (!p.spy && p.crime >= 0)
                world.peep(p.number)->needs.fill(9000), world.peep(p.number)->needs[kDrunkness] = 0;
            if (p.spy) spies.insert(p.number);
            if (caught < 0 && spies.count(p.number) && world.locked_up(p)) caught = world.round();
            if (served < 0 && spies.count(p.number) && !p.spy && !p.crime) served = world.round();
            if (p.spy == Peep::kAssassin && p.job == Peep::Job::kAttack && p.busy > 0 && shot < 0) shot = world.round();
        }
        for (const PortablePlacement& p : world.portables)
            if (p.fuse && planted < 0) planted = world.round();
    }
    std::printf("bomb laid %d, shot %d, caught %d, served %d\n", planted, shot, caught, served);
    check(planted > 0, "a saboteur lays a bomb");
    check(shot > 0, "an assassin attacks");
    check(caught > 0 && served > caught, "one is caught and serves its sentence");
}
