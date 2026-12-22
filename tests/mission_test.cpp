// Mission 1 played from its first message to its win screen, by a player that only does what the interface offers:
// read the messages, beam crates, build, hire, put junk into the recycler, open the next segment, trade.
#include <algorithm>
#include <cstdio>
#include <string>

#include <re/test.h>

#include "world/mission_run.h"

using namespace startopia;
using re::test::check;

namespace {

struct Player {
    World& world;
    MissionRun& script;

    // The first spot a room fits, near where the mission plays.
    bool spot(RoomPlacement& room) const {
        for (int y = 1; y < kSegmentCellsAcross - 1; ++y)
            for (int x = 1; x < world.wide() - 1; ++x)
                for (int turn = 0; turn < 4; ++turn) {
                    room.x = x, room.y = y, room.quarter_turns = room_scalable(room.type) ? 0 : turn;
                    if (world.can_place(room)) return true;
                }
        return false;
    }

    // A room of free size, drawn five by five and furnished: the door in the near wall, the pieces along the far one.
    bool furnished_room(RoomPlacement& room) const {
        room.along = room.across = 5;
        if (!spot(room)) return false;
        room.fittings = {{"door", room.x + 2, room.y, 0}};
        if (room.type == "berth")
            for (int i = 0; i < 5; ++i) room.fittings.push_back({"bunk", room.x + i, room.y + 4, 2});
        else
            room.fittings.push_back({"health_charts", room.x + 2, room.y + 3, 0});
        return true;
    }

    // Built or waiting for the scuzzers.
    bool under_way(const std::string& type) const { return world.standing(type) > world.count(type); }

    void act() {
        if (const Message* m = script.shown()) {
            if (m->trade) {
                script.tick(world);
                for (size_t i = 0; script.trade() && i < script.trade()->goods.size(); ++i)
                    while (script.buy(world, i)) {
                    }
                script.close_trade();
            } else {
                script.tick(world);
            }
            return;
        }
        if (world.offered_segment() == world.segments()) {
            world.open_segment();
            return;
        }
        const bool recycler = world.count("recycler") > 0 && world.resident_count() > 0;
        for (size_t i = 0; i < world.portables.size(); ++i) {
            if (world.portables[i].type == "junk" && !recycler) continue;
            if (world.beam_in(i)) return;
        }
        for (size_t slot = 0; slot < world.buffer.size(); ++slot) {
            const PortablePlacement crate = world.buffer[slot];
            if (crate.type == "junk") {
                for (const Room& room : world.rooms())
                    if (room.at.type == "recycler" && world.put_down(slot, room.at.deck, room.at.x, room.at.y)) return;
            } else if (crate.type == "technology_crate") {
                if (world.unpack(slot, 0, 0, Deck::kSub, 0)) return;
            } else if (crate.type == "scutter_crate") {
                for (int x = 1; x < 15; ++x)
                    if (world.unpack(slot, x, 11, Deck::kSub, 0)) return;
            } else if (room_scalable(crate.content)) {
                RoomPlacement room{crate.content, 0, 0, Deck::kSub, 0};
                if (furnished_room(room) && world.build(slot, room)) return;
            } else {
                RoomPlacement room{crate.content, 0, 0, Deck::kSub, 0};
                if (spot(room) && world.unpack(slot, room.x, room.y, room.deck, room.quarter_turns)) return;
            }
        }
        // More of what the technology offers, one at a time: two dine-o-mats, lavotrons and berths.
        for (const char* type : {"vendor", "lavotron", "berth"}) {
            if (!world.can_order(type) || world.standing(type) > 1 || under_way(type)) continue;
            RoomPlacement room{type, 0, 0, Deck::kSub, 0};
            if (room_scalable(type) ? furnished_room(room) && world.order(room) : spot(room) && world.order(room))
                return;
        }
        // Salt hogs to work, one Grey for the sick bay.
        const int salts = static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(), [](const Peep& p) {
            return p.resident && p.race == "salt_hog";
        }));
        const int greys = static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(),
                                                         [](const Peep& p) { return p.resident && p.race == "grey"; }));
        for (const Peep& p : world.peeps()) {
            if (p.resident) continue;
            if ((p.race == "salt_hog" && script.variable("speechcount") >= 12 && salts < 6) ||
                (p.race == "grey" && world.count("sick_bay") && !greys))
                if (world.hire(p.number)) return;
        }
    }
};

}  // namespace

RE_TEST_DATA(mission_1_is_won) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    MissionRun script(dir, 1);
    Player player{world, script};

    int spoken = 0, stage = 0;
    constexpr int kTwoHours = 2 * 3600 * World::kRoundsPerSecond;
    while (world.round() < kTwoHours && script.result() == MissionRun::Result::kRunning) {
        world.step();
        script.step(world);
        if (world.round() % World::kRoundsPerSecond == 0) player.act();
        if (script.variable("speechcount") != spoken || script.variable("stage") != stage) {
            spoken = script.variable("speechcount"), stage = script.variable("stage");
            std::printf("  %5d s: speechcount %d, stage %d, energy %d, %zu peeps\n",
                        world.round() / World::kRoundsPerSecond, spoken, stage, world.energy.stored,
                        world.peeps().size());
        }
    }
    std::string left;
    for (const Message& m : script.messages())
        for (const std::string& key : m.keys) left += key + " ";
    check(script.result() == MissionRun::Result::kWon, "not won: speechcount " + std::to_string(spoken) + ", stage " +
                                                           std::to_string(stage) + ", round " +
                                                           std::to_string(world.round()) + ", listed " + left);
    check(script.result_key() == "lev01_win01", script.result_key());
}
