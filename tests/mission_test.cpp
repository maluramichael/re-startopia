// Mission 1 played from its first message to its win or lose screen, by a player that only does what the interface
// offers: read the messages, beam crates, build, hire, put junk into the recycler, open the next segment, trade, answer
// the emergency call. Messages, trader and end screen are clicked on the panel; with STARTOPIA_SHOTS each step leaves a
// picture.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"
#include "world/hand.h"
#include "world/mission_run.h"

using namespace startopia;
using re::test::check;

namespace {

struct Player {
    World& world;
    MissionRun& script;
    MissionPanel& panel;
    bool declines = false;  // the cross for every incoming call
    int declined = 0;

    void click(const Rect& r) { panel.press(world, script, r.x + r.w / 2, r.y + r.h / 2); }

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
            const bool trade = m->trade;
            if (declines && !m->answer.empty()) {
                ++declined;
                click(panel.cross_button());
                return;
            }
            click(panel.tick_button());
            if (!trade) return;
            for (size_t i = 0; script.trade() && i < script.trade()->goods.size(); ++i)
                for (int stock = -1; script.trade() && stock != script.trade()->goods[i].stock;) {
                    stock = script.trade()->goods[i].stock;
                    click(panel.trade_item(i));
                }
            panel.cancel(script);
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

// The window of 1280x720 as the game composes it: station, crates and panels.
class Pictures {
public:
    Pictures(const std::string& dir, const MissionStart& start)
        : scene_(dir, start), hand_(dir), layout_(make_layout(1280, 720, 0, true, false)) {
        hand_.set_layout(layout_);
    }
    const Layout& layout() const { return layout_; }

    void take(const World& world, MissionRun& script, MissionPanel& panel, const std::string& name) {
        const std::optional<std::array<int, 5>> look = script.take_camera();
        if (look) camera_.glide_to(*look);
        for (int i = 0; i < 300; ++i) camera_.tick({});
        const char* folder = std::getenv("STARTOPIA_SHOTS");
        if (!folder) return;
        scene_.place(hand_.rooms(world), world.portables, world.litter(), world.segments());
        Frame frame;
        frame.scale = layout_.scale, frame.x = layout_.x, frame.y = layout_.y;
        frame.triangles = scene_.view(camera_, 0, true, std::nullopt, figures(world, 0));
        if (!panel.end_shown()) hand_.draw(world, frame.layers);
        panel.draw(world, script, frame.layers);
        Image picture(layout_.width, layout_.height);
        compose(frame, picture);
        check(write_bmp(std::string(folder) + "/" + name + ".bmp", picture), "write " + name);
    }

    // The README's wide view of the running station (tools/shots.ps1), without a message window.
    void gallery(const World& world, MissionRun& script, MissionPanel& panel) {
        const char* folder = std::getenv("STARTOPIA_SHOTS");
        if (!folder) return;
        scene_.place(hand_.rooms(world), world.portables, world.litter(), world.segments());
        float y = 0;
        for (const Room& r : world.rooms()) y += r.at.y + 2;
        const float cell = kCellSize / static_cast<float>(world.rooms().size());
        Camera camera;
        camera.position = {400, y * cell, -2000};
        camera.yaw = 1536, camera.pitch = 150;  // along the ring, into the second segment
        Frame frame;
        frame.scale = layout_.scale, frame.x = layout_.x, frame.y = layout_.y;
        frame.triangles = scene_.view(camera, 0, true, std::nullopt, figures(world, 0));
        panel.draw(world, script, frame.layers);
        Image picture(layout_.width, layout_.height);
        compose(frame, picture);
        check(write_bmp(std::string(folder) + "/gallery_station.bmp", picture), "write gallery_station");
    }

private:
    StationScene scene_;
    Hand hand_;
    Layout layout_;
    Camera camera_;
};

// One mission 1 from its start until the script ends it.
struct Play {
    Play(const std::string& game_dir, bool declines)
        : dir(game_dir + "/app"),
          start(without_crates(load_mission(dir, 1))),
          world(dir, 1, start),
          script(dir, 1),
          panel(dir, "English"),
          pictures(dir, start),
          prefix(declines ? "declined_" : "") {
        panel.set_layout(pictures.layout());
        player.declines = declines;
    }

    static MissionStart without_crates(MissionStart start) {
        start.portables.clear();
        return start;
    }

    void run() {
        int spoken = 0, stage = 0, pictured = 0;
        constexpr int kTwoHours = 2 * 3600 * World::kRoundsPerSecond;
        while (world.round() < kTwoHours && script.result() == MissionRun::Result::kRunning) {
            world.step();
            script.step(world);
            if (world.round() % World::kRoundsPerSecond == 0) {
                // A minute of typing per second of the mission: every message is read in full.
                panel.update(script, seconds += 60);
                panel.update(script, seconds += 60);
                const Message* m = script.shown();
                if (m && m->number > pictured) {
                    pictured = m->number;
                    const std::string number = prefix + std::to_string(1000 + m->number).substr(1);
                    const std::string name = number + "_" + (m->keys.empty() ? std::string("trade") : m->keys.front());
                    pictures.take(world, script, panel, name);
                    if (m->trade) {
                        script.tick(world);
                        pictures.take(world, script, panel, number + "_trade_window");
                        for (size_t i = 0; script.trade() && i < script.trade()->goods.size(); ++i)
                            while (script.buy(world, i)) {
                            }
                        script.close_trade();
                        continue;
                    }
                }
                player.act();
                if (!player.declines && world.round() == 360 * World::kRoundsPerSecond)
                    pictures.gallery(world, script, panel);
            }
            if (script.variable("speechcount") != spoken || script.variable("stage") != stage) {
                spoken = script.variable("speechcount"), stage = script.variable("stage");
                std::printf("  %5d s: speechcount %d, stage %d, energy %d, %zu peeps\n",
                            world.round() / World::kRoundsPerSecond, spoken, stage, world.energy.stored,
                            world.peeps().size());
            }
        }
        // The screen of the end.
        panel.update(script, seconds += 60);
        check(panel.end_shown(), "the end screen");
        pictures.take(world, script, panel,
                      prefix + (script.result() == MissionRun::Result::kWon ? "999_win" : "999_lose"));
    }

    // Where the script stands, for a failed check.
    std::string state() const {
        std::string out = "speechcount " + std::to_string(script.variable("speechcount")) + ", stage " +
                          std::to_string(script.variable("stage")) + ", round " + std::to_string(world.round()) +
                          ", listed ";
        for (const Message& m : script.messages())
            for (const std::string& key : m.keys) out += key + " ";
        return out;
    }

    const std::string dir;
    const MissionStart start;
    World world;
    MissionRun script;
    MissionPanel panel;
    Pictures pictures;
    const std::string prefix;  // of the pictures' names
    Player player{world, script, panel};
    double seconds = 0;
};

}  // namespace

RE_TEST_DATA(mission_1_is_won) {
    Play play(game_dir, false);
    play.run();
    check(play.script.result() == MissionRun::Result::kWon, "won: " + play.state());
    check(play.script.result_key() == "lev01_win01", play.script.result_key());
    check(play.world.count("satcom") >= 2, "two comsensors stand");
    check(play.script.variable("reply01") == MissionRun::kYes, "the emergency call is accepted");
    play.player.click(play.panel.end_button(1));
    check(play.panel.take_end() == MissionPanel::End::kNextLevel, "Next Level leaves the mission");
}

// The same mission until the call for the sick guest, which this player refuses each time it comes.
RE_TEST_DATA(mission_1_is_lost_by_declining) {
    Play play(game_dir, true);
    play.run();
    check(play.script.result() == MissionRun::Result::kLost, "lost: " + play.state());
    check(play.script.result_key() == "lev01_lose02", play.script.result_key());
    check(play.player.declined == 3, "calls declined: " + std::to_string(play.player.declined));
    check(play.world.count("satcom") >= 2, "two comsensors stand");
    check(play.world.peep_count("grey") > 0, "Greys visit");
    check(play.world.peep_count("targ") >= 4, "the Targs of the script work here");
    check(play.world.peep_count("zedem_monk") == 0, "the sick guest never comes");
    play.player.click(play.panel.end_button(1));
    check(play.panel.take_end() == MissionPanel::End::kQuit, "Quit leaves the mission");
}
