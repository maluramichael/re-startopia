// Mission 1 played from its first message to its win or lose screen, by a player that only does what the interface
// offers: read the messages, beam crates, build, hire, put junk into the recycler, open the next segment, trade, answer
// the emergency call. Messages, trader and end screen are clicked on the panel; with STARTOPIA_SHOTS each step leaves a
// picture.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <set>
#include <string>

#include <re/test.h>

#include "menu/front_end.h"
#include "platform.h"
#include "platform/files.h"
#include "shots.h"
#include "station_play.h"
#include "world/hand.h"
#include "world/mission_run.h"
#include "world/projection.h"
#include "world/save.h"

using namespace startopia;
using re::test::check;

namespace {

struct Player {
    World& world;
    MissionRun& script;
    MissionPanel& panel;
    bool declines = false;  // the cross for every incoming call
    bool hospital = false;  // mission 2
    bool merchant = false;  // mission 3
    bool prison = false;    // mission 4
    bool lenient = false;   // its brig has a single cell
    bool neglects = false;  // dismisses its doctors after the first cures
    bool dirty = false;     // no lavotrons, nothing for the scuzzers, never a look at the rubbish; takes no transports
    int declined = 0;

    void click(const Rect& r) { panel.press(world, script, r.x + r.w / 2, r.y + r.h / 2); }

    // The first spot a room fits, near where the mission plays.
    bool spot(RoomPlacement& room) const {
        for (int y = 1; y < kSegmentCellsAcross - 1; ++y)
            for (int x = world.span(Deck::kSub).first_cell() + 1; x < world.span(Deck::kSub).end_cell() - 1; ++x)
                for (int turn = 0; turn < 4; ++turn) {
                    room.x = x, room.y = y, room.quarter_turns = room_scalable(room.type) ? 0 : turn;
                    if (world.can_place(room)) return true;
                }
        return false;
    }

    // A room of free size, drawn five by five and furnished: the door in the near wall, the pieces along the far one.
    bool furnished_room(RoomPlacement& room) const {
        if (room.type == "brig") {
            const std::optional<RoomPlacement> plan = brig_plan(world, lenient ? 2 : 5);
            if (plan) room = *plan;
            if (lenient) room.fittings.resize(3);
            return plan.has_value();
        }
        room.along = room.across = 5;
        if (!spot(room)) return false;
        room.fittings = {{"door", room.x + 2, room.y, 0}};
        if (room.type == "berth")
            for (int i = 0; i < 5; ++i) room.fittings.push_back({"bunk", room.x + i, room.y + 4, 2});
        else
            room.fittings.insert(room.fittings.end(), {{"health_charts", room.x + 1, room.y + 3, 0},
                                                       {"waiting_couch", room.x + 4, room.y + 1, 0},
                                                       {"waiting_couch", room.x + 4, room.y + 2, 0},
                                                       {"waiting_couch", room.x + 4, room.y + 3, 0}});
        if (room.type == "sick_bay" && world.can_furnish("dispenser"))
            room.fittings.push_back({"dispenser", room.x + 3, room.y + 4, 2});
        return true;
    }

    // How many of a kind it wants, and how many of a race in its pay.
    int wanted(const std::string& type) const {
        if (merchant) return 0;  // every energy goes into the goods
        if (prison) return type == "securitycontrol" || (lenient && type == "brig") ? 1 : type == "sick_bay" ? 1 : 2;
        if (type == "brig" || type == "securitycontrol") return 0;
        if (dirty && type == "lavotron") return 0;
        if (type == "sick_bay") return hospital ? 5 : 0;
        return hospital && type == "lavotron" ? 5 : hospital ? 3 : 2;
    }
    int hands(const std::string& race) const {
        if (hospital) return race == "grey" ? 8 : 0;
        if (prison) return race == "gor" ? 6 : race == "grey" ? 2 : 0;
        if (merchant) return race == "targ" ? 1 : race == "salt_hog" && world.count("workshop") ? 4 : 0;
        return race == "grey" ? world.count("sick_bay") > 0 : script.variable("speechcount") >= 12 ? 6 : 0;
    }
    int residents(const std::string& race) const {
        return static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(),
                                              [&](const Peep& p) { return p.resident && p.race == race; }));
    }

    // Built or waiting for the scuzzers.
    bool under_way(const std::string& type) const { return world.standing(type) > world.count(type); }

    // What the crates on the floor and in the buffer would bring at the usual price.
    int stock_value() const {
        int sum = 0;
        for (const auto* crates : {&world.portables, &world.buffer})
            for (const PortablePlacement& p : *crates)
                if (World::goods(p.type)) sum += world.list_price(p.type, p.content);
        return sum;
    }
    void page_of(size_t item) {
        while (panel.trade_page() != item / MissionPanel::kTradeRows) {
            const Rect arrows = panel.trade_pages();
            const bool on = panel.trade_page() < item / MissionPanel::kTradeRows;
            click({on ? arrows.x + arrows.w / 2 : arrows.x, arrows.y, arrows.w / 2, arrows.h});
        }
    }
    // Sell what is paid well for, buy what is cheap; near the goal only sell, at any price.
    void deal() {
        const bool cashing_in = world.energy.stored + stock_value() >= 110000;
        const auto size = [&] { return script.trade() ? script.trade()->goods.size() : 0; };
        for (size_t i = 0; i < size(); ++i) {
            const Goods g = script.trade()->goods[i];
            if (!World::goods(g.type)) continue;
            const int usual = world.list_price(g.type, g.content);
            for (int had = -1; had != world.cargo(g.type) && world.cargo(g.type) > 0;) {
                if (script.offer(i) < (cashing_in ? 1 : usual)) break;
                had = world.cargo(g.type);
                page_of(i);
                click(panel.sell_item(i));
                if (had != world.cargo(g.type)) ++sold;
            }
        }
        for (size_t i = 0; i < size(); ++i) {
            const Goods g = script.trade()->goods[i];
            const bool factory =
                g.content == "workshop" && !world.standing("workshop") && !world.cargo(g.type, g.content);
            if (!factory &&
                (cashing_in || !World::goods(g.type) || g.price > world.list_price(g.type, g.content) * 8 / 10))
                continue;
            for (int stock = -1; stock != script.trade()->goods[i].stock && script.trade()->goods[i].stock > 0;) {
                stock = script.trade()->goods[i].stock;
                if (world.energy.stored - script.trade()->goods[i].price < 20000) break;
                page_of(i);
                click(panel.trade_item(i));
                if (factory) break;
                if (stock != script.trade()->goods[i].stock) ++bought;
            }
        }
        panel.cancel(script, 0, 0);
    }
    // Luxury goods from the factory, which sell for nearly twice what they cost there.
    void manufacture() {
        for (size_t i = 0; i < world.rooms().size(); ++i) {
            if (world.rooms()[i].at.type != "workshop") continue;
            if (world.energy.stored > 30000 && world.energy.stored + stock_value() < 100000)
                world.produce(i, "luxury_item_crate", "");
        }
    }

    // Mission 4: security scuzzers above all, one more droid and what else keeps the station going.
    void equip() {
        for (size_t i = 0; script.trade() && i < script.trade()->goods.size(); ++i) {
            const Goods g = script.trade()->goods[i];
            const bool police = g.type == "scutter_crate" && g.content == kPoliceScutter && world.police_count() < 10;
            const bool droid = g.type == "scutter_crate" && g.content != kPoliceScutter && world.scutter_count() < 4;
            const bool plan =
                g.type == "hard_plan_crate" && !world.standing(g.content) && !world.cargo(g.type, g.content);
            if (!g.stock || !(police || droid || plan) || world.energy.stored - g.price < 5000) continue;
            page_of(i);
            click(panel.trade_item(i));
        }
        panel.cancel(script, 0, 0);
    }

    int bought = 0, sold = 0;

    void act() {
        if (merchant) manufacture();
        if (const Message* m = script.shown()) {
            const bool trade = m->trade;
            if ((declines || dirty) && !m->answer.empty()) {
                ++declined;
                click(panel.cross_button());
                return;
            }
            click(panel.tick_button());
            if (!trade) return;
            if (merchant || prison) {
                merchant ? deal() : equip();
                return;
            }
            for (size_t i = 0; script.trade() && i < script.trade()->goods.size(); ++i)
                for (int stock = -1; script.trade() && stock != script.trade()->goods[i].stock;) {
                    // The hospital is run from the engineering deck: no money for the plans of the other one.
                    const Goods& g = script.trade()->goods[i];
                    if (g.type == "hard_plan_crate" && !room_allowed(g.content, Deck::kSub)) break;
                    stock = script.trade()->goods[i].stock;
                    if (panel.trade_page() != i / MissionPanel::kTradeRows) {
                        const Rect arrows = panel.trade_pages();
                        click({arrows.x + arrows.w / 2, arrows.y, arrows.w / 2, arrows.h});
                    }
                    click(panel.trade_item(i));
                }
            panel.cancel(script, 0, 0);
            return;
        }
        if (world.open_segment(Deck::kSub, world.span(Deck::kSub).end())) return;
        const bool recycler = world.count("recycler") > 0;
        for (size_t i = 0; i < world.portables.size(); ++i) {
            if (world.portables[i].type == "junk" && !recycler) continue;
            if (merchant && World::goods(world.portables[i].type)) continue;  // the goods stay on the floor
            if (dirty && world.portables[i].content == "charger" && world.cured()) continue;
            if (prison && (World::goods(world.portables[i].type) || world.portables[i].type == "bomb")) continue;
            if (world.beam_in(i)) return;
        }
        for (size_t slot = 0; slot < world.buffer.size(); ++slot) {
            const PortablePlacement crate = world.buffer[slot];
            if (crate.type == "junk") {
                for (const Room& room : world.rooms())
                    if (room.at.type == "recycler" && world.put_down(slot, room.at.deck, room.at.x, room.at.y)) return;
            } else if (crate.type == "medical_supply_crate") {
                for (const Room& room : world.rooms())
                    if (room.at.type == "sick_bay" && !room.units &&
                        world.put_down(slot, room.at.deck, room.at.x, room.at.y))
                        return;
            } else if (dirty &&
                       ((crate.type == "scutter_crate" && world.scutter_count() > 0) || crate.content == "recycler" ||
                        crate.content == "charger" || crate.content == "lavotron")) {
                continue;
            } else if (crate.type == "technology_crate" || crate.type == "furniture_plan_crate") {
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
        // The rubbish is what it is to lose by, and not a station that runs out of energy.
        if (dirty && world.cured() > 4) world.energy.stored = std::max(world.energy.stored, 2000);
        if (dirty && world.cured() > 4 && !world.sites()) {
            // The droid has no time to clean: it carries a crate to and fro.
            for (size_t i = 0; i < world.portables.size(); ++i) {
                if (world.portables[i].content != "charger") continue;
                for (int y = 12; y < 20; ++y)
                    if (world.carry(i, Deck::kSub, world.portables[i].x < 8 ? 14 : 1, y)) return;
            }
            for (size_t slot = 0; slot < world.buffer.size(); ++slot)
                for (int y = 12; world.buffer[slot].content == "charger" && y < 20; ++y)
                    if (world.put_down(slot, Deck::kSub, 1, y)) return;
        }
        if (neglects && world.cured() > 1) {
            for (const Peep& p : world.peeps())
                if (p.resident && world.fire(p.number)) return;
            return;
        }
        // More of what the technology offers, one at a time.
        for (const char* type : {"securitycontrol", "brig", "sick_bay", "vendor", "lavotron", "berth"}) {
            if (!world.can_order(type) || world.standing(type) >= wanted(type) || under_way(type)) continue;
            RoomPlacement room{type, 0, 0, Deck::kSub, 0};
            if ((room_scalable(type) ? furnished_room(room) : spot(room)) && world.order(room)) return;
        }
        // Salt hogs to work, Greys for the sick bays.
        for (const Peep& p : world.peeps())
            if (!p.resident && !p.disease && residents(p.race) < hands(p.race) && world.hire(p.number)) return;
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
        if (!shots_folder()) return;
        scene_.place(hand_.rooms(world), world.portables, world.litter(), world.span(Deck::kSub));
        scene_.guard(security(world, 0));
        Frame frame;
        frame.scale = layout_.scale, frame.x = layout_.x, frame.y = layout_.y;
        frame.triangles = scene_.view(camera_, 0, true, {}, figures(world, 0));
        if (!panel.end_shown()) hand_.draw(world, frame.layers);
        panel.draw(world, script, frame.layers);
        Image picture(layout_.width, layout_.height);
        compose(frame, picture);
        keep_shot(name, picture, "write " + name);
    }

    // The README's wide view of the running station (tools/shots.py), without a message window.
    void gallery(const World& world, MissionRun& script, MissionPanel& panel) {
        float y = 0;
        for (const Room& r : world.rooms()) y += r.at.y + 2;
        const float cell = kCellSize / static_cast<float>(world.rooms().size());
        Camera camera;
        camera.position = {400, y * cell, -2000};
        camera.yaw = 1536, camera.pitch = 150;  // along the ring, into the second segment
        view(world, script, panel, camera, "gallery_station");
    }

    // A sick bay from close by, with a patient at its health charts.
    void sick_bay(const World& world, MissionRun& script, MissionPanel& panel, const Room& room) {
        Camera camera;
        camera.position = {(room.at.x + 2.5f) * kCellSize, (room.at.y + 5.5f) * kCellSize, -1000};
        camera.pitch = 330;
        view(world, script, panel, camera, "gallery_sick_bay");
    }

private:
    void view(const World& world, MissionRun& script, MissionPanel& panel, const Camera& camera,
              const std::string& name) {
        if (!shots_folder()) return;
        scene_.place(hand_.rooms(world), world.portables, world.litter(), world.span(Deck::kSub));
        scene_.guard(security(world, 0));
        Frame frame;
        frame.scale = layout_.scale, frame.x = layout_.x, frame.y = layout_.y;
        scene_.treat(medidroids(world, 0));
        frame.triangles = scene_.view(camera, 0, true, {}, figures(world, 0));
        panel.draw(world, script, frame.layers);
        Image picture(layout_.width, layout_.height);
        compose(frame, picture);
        keep_shot(name, picture, "write " + name);
    }

    StationScene scene_;
    Hand hand_;
    Layout layout_;
    Camera camera_;
};

// One mission from its start until the script ends it.
struct Play {
    Play(const std::string& game_dir, bool declines, int number = 1)
        : dir(game_dir + "/app"),
          mission(number),
          start(without_crates(load_mission(dir, mission))),
          world(dir, mission, start),
          script(dir, mission),
          panel(dir, "English"),
          pictures(dir, start),
          prefix(mission == 1   ? declines ? "declined_" : ""
                 : mission == 2 ? "m2_"
                 : mission == 3 ? "m3_"
                                : "m4_") {
        panel.set_layout(pictures.layout());
        player.declines = declines;
        player.hospital = mission == 2;
        player.merchant = mission == 3;
        player.prison = mission == 11;
    }

    static MissionStart without_crates(MissionStart start) {
        start.portables.clear();
        return start;
    }

    void run() {
        int spoken = 0, stage = 0, pictured = 0;
        while (world.round() < most_rounds && script.result() == MissionRun::Result::kRunning) {
            world.step();
            script.step(world);
            if (world.segments() == 2) {
                const int rubbish = world.cargo("junk") + static_cast<int>(world.litter().size());
                most_rubbish = std::max(most_rubbish, rubbish);
                if (most_rubbish > 20) least_rubbish = std::min(least_rubbish, rubbish);
            }
            for (const Room& room : world.rooms())
                if (room.at.type == "recycler") recycled = std::max(recycled, room.uses);
            if (reload_every && world.round() % reload_every == 0) {
                const Bytes saved = state();
                reload(saved);
                same = same && state() == saved;
                ++reloads;
            }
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
                    if (m->trade && mission < 3) {
                        script.tick(world);
                        pictures.take(world, script, panel, number + "_trade_window");
                        if (mission == 1) sell_back(number);
                        if (script.trade()->goods.size() > MissionPanel::kTradeRows) {
                            const Rect arrows = panel.trade_pages();
                            panel.press(world, script, arrows.x + arrows.w - 2, arrows.y + 2);
                            check(panel.trade_page() == 1 && script.trade() && script.trade()->open, "the next page");
                            pictures.take(world, script, panel, number + "_trade_page_2");
                        }
                        for (size_t i = 0; script.trade() && i < script.trade()->goods.size(); ++i)
                            while (script.buy(world, i)) {
                            }
                        script.close_trade();
                        continue;
                    }
                }
                player.act();
                if (mission == 1 && !player.declines && world.round() == 360 * World::kRoundsPerSecond)
                    pictures.gallery(world, script, panel);
                for (const Room& room : world.rooms())
                    if (mission == 2 && !treated && room.at.type == "sick_bay") {
                        const int index = static_cast<int>(&room - world.rooms().data());
                        const Peep *patient = world.at_piece(index, 1, true), *doctor = world.at_piece(index, 1, false);
                        treated = patient && doctor && room.medidroids[1].state == Medidroid::State::kTreats &&
                                  room.medidroids[1].count > 5;
                        if (treated) pictures.sick_bay(world, script, panel, room);
                    }
            }
            if (script.variable("speechcount") != spoken || script.variable("stage") != stage) {
                spoken = script.variable("speechcount"), stage = script.variable("stage");
                if (mission == 11)
                    std::printf("  %d convicts, %d served, %d escaped, %d scuzzers of the police, %d cells free\n",
                                world.convict_count(), world.rehabilitated(), world.escaped(), world.police_count(),
                                world.free_cells());
                std::printf("  %5d s: speechcount %d, stage %d, energy %d, %zu peeps, %d cured, %d dead\n",
                            world.round() / World::kRoundsPerSecond, spoken, stage, world.energy.stored,
                            world.peeps().size(), world.cured(), world.deaths());
            }
        }
        if (script.result() == MissionRun::Result::kRunning) return;
        // The screen of the end.
        panel.update(script, seconds += 60);
        check(panel.end_shown(), "the end screen");
        pictures.take(world, script, panel,
                      prefix + (script.result() == MissionRun::Result::kWon ? "999_win" : "999_lose"));
    }

    // The trader of this mission wants nothing, but takes back what was just bought from it.
    void sell_back(const std::string& number) {
        const auto goods = [&] { return script.trade()->goods.front(); };
        const int energy = world.energy.stored, cash = script.trade()->cash, stock = goods().stock;
        const int crates = world.cargo(goods().type, goods().content);
        check(goods().offer > 0 && goods().offer < goods().price, "its own price is lower");
        player.click(panel.sell_item(0));
        check(world.energy.stored == energy && script.offer(0) == 0, "it wants none");
        player.click(panel.trade_item(0));
        check(world.energy.stored == energy - goods().price && goods().stock == stock - 1, "bought");
        check(script.offer(0) == goods().price, "it pays what it got");
        pictures.take(world, script, panel, number + "_trade_bought");
        player.click(panel.sell_item(0));
        check(world.energy.stored == energy && goods().stock == stock && script.trade()->cash == cash &&
                  world.cargo(goods().type, goods().content) == crates && script.offer(0) == 0,
              "and sold back at the same price");
    }

    // Everything a saved game holds.
    Bytes state() {
        Bytes out;
        Archive a(out);
        world.archive(a);
        script.archive(a);
        panel.archive(a);
        return out;
    }
    // Goes on from that state in a world, a script and a panel that know nothing of what was before.
    void reload(const Bytes& saved) {
        World new_world(dir, mission, start);
        MissionRun new_script(dir, mission);
        MissionPanel new_panel(dir, "English");
        new_panel.set_layout(pictures.layout());
        Reader in(saved);
        Archive a(in);
        new_world.archive(a);
        new_script.archive(a);
        new_panel.archive(a);
        same = same && in.done();
        world = std::move(new_world);
        script = std::move(new_script);
        panel = std::move(new_panel);
    }

    // Where the script stands, for a failed check.
    std::string progress() const {
        std::string out = "speechcount " + std::to_string(script.variable("speechcount")) + ", stage " +
                          std::to_string(script.variable("stage")) + ", round " + std::to_string(world.round()) +
                          ", listed ";
        for (const Message& m : script.messages())
            for (const std::string& key : m.keys) out += key + " ";
        return out;
    }

    const std::string dir;
    const int mission;
    const MissionStart start;
    World world;
    MissionRun script;
    MissionPanel panel;
    Pictures pictures;
    const std::string prefix;  // of the pictures' names
    Player player{world, script, panel};
    double seconds = 0;
    bool treated = false;  // a patient at the health charts was seen
    int most_rounds = 2 * 3600 * World::kRoundsPerSecond;
    int reload_every = 0;  // rounds; 0: never
    int reloads = 0;
    int most_rubbish = 0, least_rubbish = 1000;  // on the floor once the second segment is open
    int recycled = 0;                            // rounds of work at the recycler
    bool same = true;                            // what was loaded gives the same file again
};

}  // namespace

RE_TEST_DATA(mission_1_is_won) {
    Play play(game_dir, false);
    play.run();
    check(play.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    check(play.script.result_key() == "lev01_win01", play.script.result_key());
    check(play.world.count("satcom") >= 2, "two comsensors stand");
    check(play.script.variable("reply01") == MissionRun::kYes, "the emergency call is accepted");
    check(play.world.segments() == 2 && play.world.count("recycler") > 0 && play.recycled > 0, "the recycler works");
    check(play.most_rubbish > 20 && play.least_rubbish == 0,
          "rubbish cleared: " + std::to_string(play.most_rubbish) + " to " + std::to_string(play.least_rubbish));
    check(play.world.resident_count() >= 4, "residents: " + std::to_string(play.world.resident_count()));
    play.player.click(play.panel.end_button(1));
    check(play.panel.take_end() == MissionPanel::End::kNextLevel, "Next Level leaves the mission");
}

// The same mission until the call for the sick guest, which this player refuses each time it comes.
RE_TEST_DATA(mission_1_is_lost_by_declining) {
    Play play(game_dir, true);
    play.run();
    check(play.script.result() == MissionRun::Result::kLost, "lost: " + play.progress());
    check(play.script.result_key() == "lev01_lose02", play.script.result_key());
    check(play.player.declined == 3, "calls declined: " + std::to_string(play.player.declined));
    check(play.world.count("satcom") >= 2, "two comsensors stand");
    check(play.world.peep_count("grey") > 0, "Greys visit");
    check(play.world.peep_count("targ") >= 4, "the Targs of the script work here");
    check(play.world.peep_count("zedem_monk") == 0, "the sick guest never comes");
    play.player.click(play.panel.end_button(1));
    check(play.panel.take_end() == MissionPanel::End::kQuit, "Quit leaves the mission");
}

// The same mission saved and loaded every second must end like one that was never interrupted, to the byte: a field
// the saved game forgets would change the course.
RE_TEST_DATA(mission_1_goes_on_from_saved_games) {
    Play through(game_dir, false), saved(game_dir, false);
    saved.reload_every = 7;
    through.run();
    saved.run();
    check(saved.reloads > 200 && saved.same, "loaded " + std::to_string(saved.reloads) + " times");
    check(saved.script.result() == MissionRun::Result::kWon, "won: " + saved.progress());
    check(saved.world.round() == through.world.round(), "in the same round: " + saved.progress());
    check(saved.state() == through.state(), "with the same station");
}

// The panel at the top left: the camera button brings the ball and the slider out, the slider moves the camera, and
// what is under the pointer lights up.
RE_TEST_DATA(mission_panel_moves_the_camera) {
    const std::string dir = game_dir + "/app";
    Window window("test", 640, 480, true);
    StationPlay station(dir, 1);
    station.set_layout(make_layout(640, 480, 0, true, false));
    station.clock = 0;
    station.keys = CameraInput();
    int tick = 0;
    const auto run = [&](int ticks) {
        for (const int end = tick + ticks; tick < end; ++tick) {
            station.clock = (tick + 0.5) / 24;
            station.run(window);
        }
        station.settle(*station.clock);
    };
    const auto shot = [&](const char* name) {
        Image out(kSceneWidth, kSceneHeight);
        compose(station.view(*station.clock, true), out);
        keep_shot(name, out, "write");
        return out;
    };
    const auto at = [&](const Rect& r, int down = 0) { station.point(r.x + r.w / 2, r.y + r.h / 2 + down); };
    const auto lit = [&](const Rect& r) {
        const Image image = shot("hud_deck");
        int n = 0;
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x) n += (image.at(x, y) >> 8 & 255) > 200;
        return n;
    };
    run(48);
    station.point(300, 300);
    const int dark = lit(station.panel.deck_button(1));
    at(station.panel.deck_button(1));
    check(lit(station.panel.deck_button(1)) > dark + 20, "the button under the pointer lights up");

    // Without the controls a press where they would be does nothing.
    at(station.panel.camera_slider(), -12);
    station.press();
    check(station.panel.held() == MissionPanel::Hold::kNone, "no slider yet");
    const Rect closed = station.panel.camera_button();
    at(closed);
    station.press();
    check(station.panel.camera_button().y == closed.y + 40, "the controls push the buttons down");
    const float before = station.camera.position.z;
    at(station.panel.camera_slider(), 12);
    station.press();
    check(station.panel.held() == MissionPanel::Hold::kSlider, "the slider is held");
    run(24);
    shot("hud_camera_controls");
    const float low = station.camera.position.z;
    check(low > before + 100, "held at its lower end the camera sinks");
    at(station.panel.camera_slider(), -12);
    run(24);
    check(station.camera.position.z < low - 100, "at its upper end it rises");
    station.release();
    run(24);
    const float still = station.camera.position.z;
    run(24);
    check(std::abs(station.camera.position.z - still) < 5, "let go it stays");
    at(station.panel.camera_ball());
    station.press();
    check(station.panel.held() == MissionPanel::Hold::kBall, "the ball");
    station.release();
    at(station.panel.camera_button());
    station.press();
    check(station.panel.camera_button().y == closed.y, "and away again");
}

// A crate unpacked through its window in the running game: it opens under its sheet and closes when the plan is put
// away.
RE_TEST_DATA(mission_crate_window_opens_the_crate) {
    Window window("test", 640, 480, true);
    StationPlay station(game_dir + "/app", 1);
    station.set_layout(make_layout(640, 480, 0, true, false));
    station.clock = 0;
    station.keys = CameraInput();
    int tick = 0;
    const auto run = [&](int ticks) {
        for (const int end = tick + ticks; tick < end; ++tick) {
            station.clock = (tick + 0.5) / 24;
            station.run(window);
        }
        station.settle(*station.clock);
    };
    const auto shot = [&](const char* name) {
        Image out(kSceneWidth, kSceneHeight);
        compose(station.view(*station.clock, true), out);
        keep_shot(name, out, "write");
    };
    run(2);
    World& world = station.world;
    const PortablePlacement crate{"hard_plan_crate", "port", 8, 10, Deck::kSub, 0};
    world.add_portable(crate);
    station.camera.position = {crate.x * kCellSize, (crate.y + 3) * kCellSize, -900};
    station.camera.pitch = 250;
    run(2);
    shot("play_crate_beamed");
    run(46);  // solid; a little later the mission's first message comes up and takes the clicks
    const auto at = screen_of(station.seen(), {(crate.x + 0.5f) * kCellSize, (crate.y + 0.5f) * kCellSize, -50});
    check(at.has_value(), "in sight");
    station.point((*at)[0], (*at)[1]);  // in a window of the design size these are its pixels
    shot("play_crate_closed");
    station.cancel();
    run(1);
    const std::optional<Rect> icon = station.hand.crate_icon(world);
    check(icon.has_value() && world.crate_shows().empty(), "its window, the crate still shut");
    if (!icon) return;
    station.point(icon->x + icon->w / 2, icon->y + icon->h / 2);
    station.press();
    station.point(150, 180);  // the blueprint follows the pointer: away from the crate
    run(24);
    check(world.crate_shows().size() == 1 && !world.crate_shows()[0].used, "open");
    shot("play_crate_open");
    station.cancel();
    run(24);
    check(world.crate_shows().empty(), "closed again");
}

// Save and Load of the pause menu, through the file on disk. The menu itself: front_end_pause_menu.
RE_TEST_DATA(saved_game_from_the_pause_menu) {
    const std::string dir = game_dir + "/app";
    const auto layout = make_layout(640, 480, 0, true, false);
    Window window("test", 640, 480, true);
    StationPlay station(dir, 1);
    station.set_layout(layout);
    station.clock = 0;
    for (int tick = 0; tick < 60 * 24; ++tick) {
        station.clock = (tick + 0.5) / 24;
        CameraInput keys;
        keys.right = tick > 1000;
        station.keys = keys;
        station.run(window);
        station.settle(*station.clock);
        if (tick % 48 == 0 && station.script.shown() && !station.script.shown()->trade)
            station.script.tick(station.world);
        if (tick % 48 == 24 && !station.world.portables.empty()) station.world.beam_in(0);
    }
    check(station.world.round() > 350 && !station.world.buffer.empty(), "a mission under way");

    station.escape();  // Save is chosen in the pause menu, while the mission stands still

    const std::string path = temp_folder() + "startopia-test.sav";
    const Bytes file = station.save();
    check(write_file(path, {1, 2, 3}) && write_file(path, file), "written over an older one");
    const auto loaded = StationPlay::load(dir, read_file(path));
    std::remove(path.c_str());
    check(!loaded->paused() && loaded->mission == 1 && loaded->level_seed == station.level_seed, "the mission runs");
    check(loaded->world.round() == station.world.round(), "in the same round");
    check(loaded->camera.position.x == station.camera.position.x && loaded->camera.yaw == station.camera.yaw,
          "the camera is where it was");
    check(loaded->seconds() >= *station.clock && loaded->seconds() < *station.clock + 30, "the clock goes on");
    loaded->clock = station.clock;
    check(loaded->save() == file, "saved again it is the same file");
    // Both go on alike, with the same picture.
    if (station.paused()) station.escape();
    loaded->set_layout(layout);
    for (int tick = 60 * 24; tick < 90 * 24; ++tick)
        for (StationPlay* play : {&station, loaded.get()}) {
            play->clock = (tick + 0.5) / 24;
            play->keys = CameraInput();
            play->run(window);
            play->settle(*play->clock);
        }
    check(loaded->save() == station.save(), "half a minute later they are still the same");
    station.point(0, 0), loaded->point(0, 0);
    Image a(640, 480), b(640, 480);
    compose(station.view(*station.clock, true), a);
    compose(loaded->view(*loaded->clock, true), b);
    check(a.px == b.px, "and look the same");

    // What is no saved game of this version is refused.
    const auto refused = [&](const Bytes& bad) {
        try {
            StationPlay::load(dir, bad);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    Bytes flipped = file, version = file;
    flipped[file.size() / 2] ^= 1;
    ++version[8];
    check(refused(flipped), "a flipped bit");
    check(refused(version), "another version");
    check(refused(Bytes(file.begin(), file.end() - 1)), "cut off");
    check(refused(Bytes(file.begin(), file.begin() + 10)), "cut off in the header");
    check(refused({}), "empty");
}

// Two players of one computer: each has saved games and opened missions of its own, and both are there again when the
// program starts anew.
RE_TEST_DATA(saved_games_and_progress_of_a_profile) {
    const std::string dir = game_dir + "/app", list = temp_folder() + "startopia-test-profiles.txt";
    using Id = FrontEnd::Id;
    const auto press = [](FrontEnd& front, Id id, int row = -1) {
        for (const FrontEnd::Control& c : front.controls())
            if (c.id == id && c.row == row && c.enabled) {
                front.click(c.hit.x + c.hit.w / 2, c.hit.y + c.hit.h / 2);
                return true;
            }
        return false;
    };
    const auto rows = [](const FrontEnd& front) {
        const std::vector<FrontEnd::Control> all = front.controls();
        return std::count_if(all.begin(), all.end(), [](const FrontEnd::Control& c) { return c.id == Id::kRow; });
    };
    const auto enter = [&](FrontEnd& front, int profile) {
        return press(front, Id::kRow, profile) && press(front, Id::kForward) && front.screen() == Screen::kMain;
    };
    const auto create = [&](FrontEnd& front, const char* name) {
        press(front, Id::kNew);
        for (const char* c = name; *c; ++c) front.type(*c);
        front.type('\r');
    };
    // A list as the first versions wrote it, names only.
    const std::string old = "Ann\n";
    check(write_file(list, Bytes(old.begin(), old.end())), "the list of profiles");

    Bytes saved;
    std::string file, other;
    {
        FrontEnd front(dir, "English", list);
        create(front, "ann");
        check(front.profiles() == std::vector<std::string>({"Ann", "ann"}), "both profiles");
        check(press(front, Id::kForward), "the new one is chosen");
        other = front.save_file(1);
        check(press(front, Id::kBack) && enter(front, 0), "the first one");
        file = front.save_file(1);
        std::remove(file.c_str());
        std::remove(other.c_str());
        check(!file.empty() && file != other && front.save_file(2) != file, "a file for each profile and mission");

        check(press(front, Id::kLoad) && front.screen() == Screen::kLoad, "Play Saved Game");
        check(rows(front) == 0 && !press(front, Id::kForward), "nothing is saved yet");
        check(press(front, Id::kBack) && front.screen() == Screen::kMain, "back to the main menu");
        check(front.missions().size() == 6, "only the first mission is open");

        StationPlay station(dir, 1);
        for (int round = 0; round < 500; ++round) {
            station.world.step(), station.script.step(station.world);
            if (round % 12 == 0 && station.script.shown()) station.script.tick(station.world);
        }
        station.clock = 500.5 / World::kRoundsPerSecond;
        saved = station.save();
        check(write_file(front.save_file(1), saved), "saved");
        front.won(1);
        check(front.missions().size() == 7 && front.missions().back().folder == 2, "winning opens mission 2");
        check(next_mission(1) == 2 && next_mission(2) == 3, "Next Level goes there and on to mission 3");
        check(next_mission(3) == 11 && next_mission(11) == 12, "then to mission 4 and on to mission 5");
        check(next_mission(12) == 5 && next_mission(5) == 6, "and on to mission 6 and 7");
        check(next_mission(6) == 7 && next_mission(7) == 8, "and on to mission 8 and 9");
        check(next_mission(8) == 9 && next_mission(9) == 0, "mission 10 is the last one");
        check(ends_campaign(9) && !ends_campaign(8), "and its victory brings the credits");
        front.won(1);
        front.won(30);
        check(front.missions().size() == 7, "nothing else opens more");
    }
    {
        FrontEnd front(dir, "English", list);
        check(enter(front, 1) && front.missions().size() == 6 && front.saves().empty(),
              "the other profile has nothing");
        check(press(front, Id::kBack) && enter(front, 0), "back to the first");
        check(front.missions().size() == 7, "mission 2 is still open");
        check(press(front, Id::kLoad) && rows(front) == 1 && !press(front, Id::kForward), "one saved game");
        check(press(front, Id::kRow, 0) && press(front, Id::kForward), "it is chosen and started");
        check(front.from_save() && front.chosen_save() == file, "a file of the time before the names");
        const auto loaded = StationPlay::load(dir, read_file(front.chosen_save()));
        check(loaded->world.round() == 500, "the mission goes on in its round");
        loaded->clock = 500.5 / World::kRoundsPerSecond;
        check(loaded->save() == saved, "as it was");

        front.return_to_missions();
        check(press(front, Id::kRow, 6) && press(front, Id::kForward), "mission 2 from the list");
        check(front.started_mission() == 2 && !front.from_save(), "from its beginning");
        front.won(2);
        front.return_to_missions();
        check(front.missions().size() == 8 && front.missions().back().folder == 3, "winning opens mission 3");
        check(press(front, Id::kRow, 7) && press(front, Id::kForward), "mission 3 from the list");
        check(front.started_mission() == 3 && !front.from_save(), "from its beginning too");
        front.won(3);
        front.return_to_missions();
        check(front.missions().size() == 9 && front.missions().back().folder == 11, "winning opens mission 4");
        check(press(front, Id::kRow, 8) && press(front, Id::kForward), "mission 4 from the list");
        check(front.started_mission() == 11 && !front.from_save(), "from its beginning as well");
        front.won(11);
        front.return_to_missions();
        check(front.missions().size() == 10 && front.missions().back().folder == 12, "winning opens mission 5");
        front.won(12);
        front.return_to_missions();
        check(front.missions().size() == 11 && front.missions().back().folder == 5, "winning opens mission 6");
        front.won(5);
        front.return_to_missions();
        check(front.missions().size() == 12 && front.missions().back().folder == 6, "winning opens mission 7");
        front.won(6);
        front.return_to_missions();
        check(front.missions().size() == 13 && front.missions().back().folder == 7, "winning opens mission 8");
        front.won(7);
        front.return_to_missions();
        check(front.missions().size() == 14 && front.missions().back().folder == 8, "winning opens mission 9");
        front.won(8);
        front.return_to_missions();
        check(front.missions().size() == 15 && front.missions().back().folder == 9, "winning opens mission 10");
        front.won(9);
        front.return_to_missions();
        check(front.missions().size() == 15, "nothing comes after it");
        check(press(front, Id::kBack) && press(front, Id::kBack) && press(front, Id::kDelete) && press(front, Id::kYes),
              "the profile is deleted");
        check(!path_exists(file), "and its saved game with it");
        create(front, "Ann");
        check(press(front, Id::kForward) && front.missions().size() == 6, "a new one of that name starts anew");
    }
    std::remove(list.c_str());
}

// Mission 2, a hospital: a hundred cured, with five calls for help and an inspector on the way.
RE_TEST_DATA(mission_2_is_won) {
    Play play(game_dir, false, 2);
    play.run();
    const World& world = play.world;
    check(play.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    check(play.script.result_key() == "lev02_win01", play.script.result_key());
    check(world.cured() >= 100 && world.deaths() <= 10,
          std::to_string(world.cured()) + " cured, " + std::to_string(world.deaths()) + " dead");
    for (int transport = 1; transport <= 5; ++transport)
        std::printf("  transport %d: %d came, %d cured, %d dead\n", transport, world.arrived(transport),
                    world.cured(transport), world.deaths(transport));
    check(play.treated, "a doctor and a patient at the health charts");
    check(world.arrived(1) == 8 && world.cured(1) == 8, "the first emergency is cured");
    check(play.script.variable("inspectorarrived") + play.script.variable("inspectorcount") > 0, "inspectors come");
    check(world.segments() == 2 && world.first_segment() == 8, "the second segment is open");
    play.player.click(play.panel.end_button(1));
    check(play.panel.take_end() == MissionPanel::End::kNextLevel && next_mission(2) == 3,
          "Next Level goes to mission 3");
}

// The same without doctors once the first patients are cured: the others die.
RE_TEST_DATA(mission_2_is_lost_by_neglect) {
    Play play(game_dir, false, 2);
    play.player.neglects = true;
    play.run();
    check(play.script.result() == MissionRun::Result::kLost, "lost: " + play.progress());
    check(play.script.result_key() == "lev02_death10", play.script.result_key());
    check(play.world.deaths() > 10, std::to_string(play.world.deaths()) + " dead");
}

// The health inspectors: whoever lets litter lie and vermin grow is warned twice, the third time it is over.
RE_TEST_DATA(mission_2_is_lost_by_the_inspectors) {
    Play play(game_dir, false, 2);
    play.player.dirty = true;
    play.run();
    const World& world = play.world;
    check(play.script.result() == MissionRun::Result::kLost, "lost: " + play.progress());
    check(play.script.variable("inspectorwarning") == 3, std::to_string(play.script.variable("inspectorwarning")));
    check(play.script.result_key() == "lev02_inspectors05", play.script.result_key());
    check(!world.vermin().empty(), std::to_string(world.vermin().size()) + " vermin, " +
                                       std::to_string(world.litter().size()) + " litter, " +
                                       std::to_string(world.cured()) + " cured");
}

RE_TEST_DATA(mission_2_goes_on_from_saved_games) {
    Play through(game_dir, false, 2), saved(game_dir, false, 2);
    saved.reload_every = 41;
    constexpr int kRounds = 600 * World::kRoundsPerSecond;
    through.most_rounds = saved.most_rounds = kRounds;
    through.run();
    saved.run();
    check(saved.reloads > 80 && saved.same, "loaded " + std::to_string(saved.reloads) + " times");
    check(saved.world.cured() > 9 && saved.script.counters().size() == 1,
          "patients and the counter: " + saved.progress());
    check(saved.state() == through.state(), "the same station after ten minutes");
}

// The entertainment deck of mission 2: scuzzers take the lift up and build, visitors follow them, use a shop, the motel
// and a love nest with its Siren, and pay.
RE_TEST_DATA(mission_2_entertainment_deck) {
    const std::string dir = game_dir + "/app";
    World world(dir, 2, load_mission(dir, 2));
    MissionRun script(dir, 2);
    for (int i = 0; i < 3 * World::kRoundsPerSecond; ++i) world.step(), script.step(world);
    check(world.locked(Deck::kMid), "the script closes it at the start");
    world.energy.stored = 200000;
    const auto plan = [&](const char* type) {
        world.buffer.push_back({"hard_plan_crate", type, 0, 0, Deck::kSub, 0});
        return world.buffer.size() - 1;
    };
    RoomPlacement shop{"shop_general", 2, 4, Deck::kMid, 0};
    check(!world.can_place(shop), "not while the deck is closed");
    world.lock(Deck::kMid, false);
    check(!world.can_place({"shop_general", 2, 4, Deck::kSub, 0}), "no shop in the engineering deck");

    for (int i = 0; i < 4; ++i) {
        world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
        check(world.unpack(world.buffer.size() - 1, 6 + i, 16, Deck::kSub, 0), "a scuzzer");
    }
    check(world.unpack(plan("shop_general"), 2, 4, Deck::kMid, 0), "the shop");
    check(world.unpack(plan("hotel_one"), 9, 4, Deck::kMid, 0), "the motel");
    check(world.unpack(plan("plaza_lamp"), 2, 10, Deck::kMid, 0), "a lamp");
    check(world.unpack(plan("plaza_bench"), 5, 10, Deck::kMid, 0), "a bench");
    RoomPlacement nest{"love_nest", 8, 14, Deck::kMid, 0};
    nest.along = 4, nest.across = 4;
    nest.fittings = {{"door", 9, 14, 0}, {"love_chair", 8, 15, 0}, {"love_bench", 10, 15, 0}};
    const size_t crate = plan("love_nest");
    check(world.build(crate, nest), "the love nest");
    const auto built = [&] {
        for (const Room& room : world.rooms())
            if (!room.built()) return false;
        return true;
    };
    for (int i = 0; i < 6000 && !built(); ++i) world.step();
    check(built(), "the scuzzers build on the other deck");

    const auto guest = [&](const char* race, Need need, bool resident) {
        Guest who;
        who.race = race, who.resident = resident;
        who.needs.fill(kNeedMost);
        who.needs[need] = 1000;
        who.at = {{14, 20}};
        world.add_peep(who);
        return world.peeps().back().number;
    };
    // Whether that one gets into a room of the kind within three minutes, pays, and has the need served afterwards.
    const auto serves = [&](int number, const char* room, Need need) {
        const int money = world.peep(number)->money;
        bool inside = false;
        for (int i = 0; i < 1080; ++i) {
            world.step();
            const Peep* p = world.peep(number);
            if (!p) return false;
            const bool in = p->job == Peep::Job::kUse && world.rooms()[static_cast<size_t>(p->target)].at.type == room;
            if (in) inside = p->deck == Deck::kMid;
            if (inside && !in) break;
        }
        const Peep* p = world.peep(number);
        std::printf("  %s: need %d, paid %d\n", room, p->needs[need], money - p->money);
        return inside && p->needs[need] > 3000 && p->money < money;
    };
    check(serves(guest("salt_hog", kFun, false), "shop_general", kFun), "shopping");
    check(serves(guest("grey", kSleep, false), "hotel_one", kSleep), "a night in the motel");
    guest("siren", kFun, true);
    check(serves(guest("salt_hog", kLove, false), "love_nest", kLove), "love");
}

// Mission 2 with the entertainment deck open and these rooms of it standing.
MissionStart fun_deck(const std::string& game_dir, std::initializer_list<RoomPlacement> rooms) {
    MissionStart start = load_mission(game_dir + "/app", 2);
    start.rooms.insert(start.rooms.end(), rooms);
    return start;
}

// A salt hog at the port's end of the engineering deck who lacks nothing but that.
int fun_guest(World& world, Need need) {
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    Guest who;
    who.race = "salt_hog";
    who.needs.fill(kNeedMost);
    who.needs[need] = 1000;
    who.at = {{14, 20}};
    world.add_peep(who);
    return world.peeps().back().number;
}

// Steps until the condition holds; false after that many rounds.
template <class Done>
bool step_until(World& world, int rounds, Done done) {
    for (int i = 0; i < rounds && !done(); ++i) world.step();
    return done();
}

RE_TEST_DATA(port_queue_lets_out_four_per_cycle) {
    const std::string dir = game_dir + "/app";
    World world(dir, 1, Play::without_crates(load_mission(dir, 1)));
    world.energy.stored = 100000;
    for (int i = 0; i < 11; ++i) {
        Guest guest{"salt_hog", true};
        guest.transport = 1 << (i + 1);
        world.add_peep(guest);
    }
    Guest placed{"grey"};
    placed.at = {{14, 20}};
    world.add_peep(placed);
    check(world.arrived() == 1 && world.peeps().front().race == "grey", "only a guest with coordinates is here");
    world.step();
    check(world.arrived() == 1, "the rest wait for a port");
    const RoomPlacement port{"port", 9, 24};
    world.add_room(port, room_footprint(port));
    bool on_time = true;
    for (int round = 0; round <= 216; ++round) {
        world.step();
        const int expected = round < 108 ? 4 : round < 216 ? 8 : 11;
        on_time =
            on_time && world.arrived() == 1 + expected && world.arrived(expected) == 1 && !world.arrived(expected + 1);
    }
    check(on_time, "four, four and three, in order, 108 rounds apart");
    const RoomPlacement second{"port", 2, 4};
    world.add_room(second, room_footprint(second));
    for (int i = 0; i < 5; ++i) world.add_peep({"grey"});
    world.step();
    check(world.arrived() == 16 && world.rooms().back().uses == 4, "a second port works while the first is busy");
}

RE_TEST_DATA(port_queue_length_reads_in_script) {
    const std::string dir = game_dir + "/app";
    MissionStart start;
    start.rooms.push_back({"port", 9, 24});
    start.energy = 100000;
    World world(dir, 1, start);
    MissionRun script(dir, 1);
    world.set_arrivals("grey", 1, 50);
    for (int i = 0; i < 6; ++i) world.add_peep({"salt_hog", true});
    for (int i = 0; i < 12 * World::kRoundsPerSecond; ++i) world.step();
    check(script.read(world, "portqueuestandard") == 12 && world.arrived() == 4, "over ten regular visitors wait");
    world.set_arrivals("grey", 0, 50);
    check(step_until(world, 108, [&] { return world.arrived() == 8; }), "another load");
    check(world.peep_count("salt_hog") == 6 && script.read(world, "portqueuestandard") == 10,
          "the last two script guests go first");
}

RE_TEST_DATA(mission_reads_portqueuepriority) {
    const std::string dir = game_dir + "/app";
    MissionStart start;
    start.rooms.push_back({"port", 9, 24});
    start.energy = 100000;
    World world(dir, 1, start);
    MissionRun script(dir, 1);
    check(script.read(world, "portqueuepriority") == 0, "nobody waits at first");
    for (int i = 0; i < 9; ++i) world.add_peep({"salt_hog", true});
    Guest placed{"grey"};
    placed.at = {{14, 20}};
    world.add_peep(placed);
    check(script.read(world, "portqueuepriority") == 9 && script.read(world, "portqueuestandard") == 0,
          "script guests without a place wait, apart from the regular visitors");
    world.step();
    check(script.read(world, "portqueuepriority") == 5, "the port has taken four");
}

RE_TEST_DATA(mission_reads_turdite_count) {
    const std::string dir = game_dir + "/app";
    World world(dir, 1, MissionStart{});
    MissionRun script(dir, 1);
    check(script.read(world, "turdite_count") == 0, "none at first");
    world.portables.push_back({"turdite", "", 14, 20});
    world.buffer.push_back({"turdite", ""});
    world.buffer.push_back({"ore_crate", ""});
    check(script.read(world, "turdite_count") == 2, "on the deck and in the pattern buffer");
}

RE_TEST_DATA(port_queue_saved_and_loaded) {
    const std::string dir = game_dir + "/app";
    MissionStart start;
    start.rooms.push_back({"port", 9, 24});
    start.energy = 100000;
    World world(dir, 1, start);
    for (int i = 0; i < 4; ++i) world.add_peep({"salt_hog", true});
    world.step();
    Guest guest{"grey", true, {3, 2, 1}};
    guest.transport = 8;
    world.add_peep(guest);
    world.set_arrivals("targ", 1, 2);
    while (world.round() < 30) world.step();
    Bytes saved;
    Archive out(saved);
    world.archive(out);
    World loaded(dir, 1, start);
    Reader reader(saved);
    Archive back(reader);
    loaded.archive(back);
    check(loaded.port_queue_standard() == 5 && loaded.arrived() == 4, "the waiting visitors survive the save");
    while (loaded.round() < 108) loaded.step();
    check(loaded.arrived() == 4, "the port is still busy");
    loaded.step();
    check(loaded.arrived(3) == 1 && loaded.peeps().at(4).talent == guest.talent, "the guest keeps its details");
    check(loaded.peep_count("targ") == 2 && !loaded.port_queue_standard(), "regular visitors respect the limit");
}

RE_TEST_DATA(mission_2_lift_ride_takes_its_time) {
    World world(game_dir + "/app", 2, fun_deck(game_dir, {{"shop_general", 2, 4, Deck::kMid, 0}}));
    const int number = fun_guest(world, kFun);
    const auto peep = [&] { return world.peep(number); };
    check(step_until(world, 600, [&] { return peep()->deck == Deck::kMid; }), "it takes the lift");
    const Peep arrived = *peep();
    check(world.appearing(arrived) && arrived.lift.from == Deck::kSub && arrived.x == arrived.lift.x &&
              arrived.y == arrived.lift.y && arrived.heading == ((arrived.lift.heading + 1024) & 2047),
          "out of the same lift on the other deck, facing back");
    const auto in_lift = [&](Deck deck, Figure::Ride ride) {
        const std::vector<Figure> all = figures(world, 0, deck);
        return std::count_if(all.begin(), all.end(), [&](const Figure& f) { return f.suck >= 0 && f.ride == ride; });
    };
    check(in_lift(Deck::kSub, Figure::kLeavesUp) == 1 && in_lift(Deck::kMid, Figure::kArrivesUp) == 1,
          "vanishing below and appearing above");
    for (int i = 1; i < World::kAppearRounds; ++i) {
        world.step();
        check(peep()->x == arrived.x && peep()->y == arrived.y, "it does not walk yet");
    }
    world.step();
    check(!world.appearing(*peep()) && !in_lift(Deck::kMid, Figure::kArrivesUp), "there");
    check(in_lift(Deck::kSub, Figure::kLeavesUp) == 1, "the other end takes twice as long");
    check(step_until(world, 8, [&] { return peep()->x != arrived.x || peep()->y != arrived.y; }), "and walks on");
    for (int i = 0; i < World::kVanishRounds; ++i) world.step();
    check(!in_lift(Deck::kSub, Figure::kLeavesUp), "gone below");
}

RE_TEST_DATA(mission_2_criminals_shoplift) {
    for (const bool criminal : {false, true}) {
        World world(game_dir + "/app", 2, fun_deck(game_dir, {{"shop_general", 2, 4, Deck::kMid, 0}}));
        world.buffer.push_back({"scutter_crate", kPoliceScutter, 0, 0, Deck::kSub, 0});
        const size_t crate = world.buffer.size() - 1;
        const int number = fun_guest(world, kFun);
        const auto peep = [&] { return world.peep(number); };
        const int money = peep()->money;
        check(step_until(world, 1200, [&] { return peep()->job == Peep::Job::kUse; }), "into the shop");
        check(peep()->money == money, "nothing to pay on the way in");
        // A criminal only from now on: a police droid that sees one does not wait for the theft. 600: always tempted.
        if (criminal) peep()->crime = 600;
        check(world.unpack(crate, 2, 9, Deck::kMid, 0), "a police droid within earshot of the shop");
        check(step_until(world, World::kShopRounds, [&] { return peep()->job != Peep::Job::kUse; }), "served");
        const auto after = std::count_if(world.scuzzers().begin(), world.scuzzers().end(), [&](const Scuzzer& s) {
            return s.job == Scuzzer::Job::kArrest && s.target == number;
        });
        check(peep()->wrapper, "with its goods");
        if (criminal) check(peep()->money == money && after == 1, "unpaid, and the police droid is after it");
        if (!criminal) check(peep()->money < money && after == 0, "paid on the way out");
    }
}

// An empty shop: a crate of its goods in the pattern buffer fills it for free, also with an empty store; without one
// the energy is paid, and without either nobody is served.
RE_TEST_DATA(shop_restocks_from_a_crate) {
    const struct {
        const char *shop, *crate, *other;
    } kinds[] = {{"shop_general", "food_supply_crate", "luxury_item_crate"},
                 {"shop_music", "luxury_item_crate", "food_supply_crate"}};
    for (const auto& kind : kinds) {
        enum { kCrate, kCrateNoEnergy, kEnergy, kNothing };
        for (const int with : {kCrate, kCrateNoEnergy, kEnergy, kNothing}) {
            const std::string what = std::string(kind.shop) + " " + std::to_string(with) + ": ";
            // The collectors keep the shop lit while the store is empty.
            World world(
                game_dir + "/app", 2,
                fun_deck(game_dir, {{"collector", 1, 22}, {"collector", 20, 22}, {kind.shop, 2, 4, Deck::kMid, 0}}));
            const int number = fun_guest(world, kFun);
            const auto shop = [&]() -> const Room& {
                return *std::find_if(world.rooms().begin(), world.rooms().end(),
                                     [&](const Room& r) { return r.at.type == kind.shop; });
            };
            const_cast<Room&>(shop()).units = 0;
            const bool crate = with == kCrate || with == kCrateNoEnergy;
            const bool poor = with == kCrateNoEnergy || with == kNothing;
            world.buffer = {{kind.other}, {"ore_crate"}};
            if (crate) world.buffer.push_back({kind.crate});
            const auto inside = [&] { return world.peep(number) && world.peep(number)->job == Peep::Job::kUse; };
            // The price tag over the shop says what the load cost.
            const auto paid = [&] {
                return std::any_of(world.price_tags().begin(), world.price_tags().end(),
                                   [&](const PriceTag& tag) { return tag.deck == Deck::kMid && tag.amount < 0; });
            };
            const auto round = [&] {
                if (poor) world.energy.stored = 0;
                return inside();
            };
            const bool served = step_until(world, 1200, round);
            check(served == (with != kNothing), what + "served");
            check(shop().working(), what + "the shop is open");
            if (!served) continue;
            check(shop().units == world.stock_max(shop()) - 1, what + "full but for what the customer takes");
            check(paid() == !crate, what + "energy only without a crate");
            check(world.buffer.size() == 2 && world.buffer[0].type == kind.other && world.buffer[1].type == "ore_crate",
                  what + "one crate of its goods used up, the others left alone");
        }
    }
}

RE_TEST_DATA(mission_2_motel_doors_and_windows) {
    World world(game_dir + "/app", 2, fun_deck(game_dir, {{"hotel_one", 9, 4, Deck::kMid, 0}}));
    const std::array<int, 2> guests{fun_guest(world, kSleep), fun_guest(world, kSleep)};
    size_t motel = 0;
    while (world.rooms()[motel].at.type != "hotel_one") ++motel;
    const Room& room = world.rooms()[motel];
    const auto now = [&] { return occupancies(world, 1, Deck::kMid).at(0); };
    check(now().lit == 0 && now().door == 0, "shut and dark");
    const int money = world.peep(guests[0])->money;
    check(step_until(world, 900, [&] { return room.door == World::kDoorSteps; }), "the door opens");
    check(now().door == 1 && now().lit == 0, "the guest still outside");
    const auto windows = [&] {
        int lit = 0;
        for (int i = 0; i < World::compartments("hotel_one"); ++i) lit += now().lit >> i & 1;
        return lit;
    };
    check(step_until(world, 60, [&] { return windows() == 1; }), "a window lights up");
    check(room.door == 0, "behind the shut door");
    check(step_until(world, 300, [&] { return windows() == 2; }), "and another one");
    const auto shown = [&] {
        const std::vector<Figure> all = figures(world, 0, Deck::kMid);
        return std::count_if(all.begin(), all.end(), [](const Figure& f) { return f.model == Figure::kSaltHog; });
    };
    check(shown() == 0, "both are inside");
    bool opened = false;
    check(step_until(world, 3000,
                     [&] {
                         opened = opened || (windows() < 2 && room.door > 0);
                         return world.peep(guests[0])->job != Peep::Job::kUse &&
                                world.peep(guests[1])->job != Peep::Job::kUse;
                     }),
          "and out again");
    check(opened, "through the door");
    check(windows() == 0 && world.peep(guests[0])->needs[kSleep] > 3000 && world.peep(guests[0])->money < money,
          "rested, paid and dark");
    check(step_until(world, 30, [&] { return room.door == 0 && !room.door_held; }), "shut");
}

// Each plan is bought, set down, built and slept in, is counted, and lasts through a saved game. A world for each, so
// that the guest has no other bed to choose.
RE_TEST_DATA(mission_2_two_and_three_star_hotels) {
    const MissionStart start = load_mission(game_dir + "/app", 2);
    for (const RoomPlacement& hotel :
         {RoomPlacement{"hotel_two", 2, 4, Deck::kMid, 0}, RoomPlacement{"hotel_three", 8, 12, Deck::kMid, 0}}) {
        const std::string& type = hotel.type;
        std::printf("  %s\n", type.c_str());
        World world(game_dir + "/app", 2, start);
        world.lock(Deck::kMid, false);
        world.energy.stored = 200000;
        for (int i = 0; i < 4; ++i) {
            world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
            check(world.unpack(world.buffer.size() - 1, 6 + i, 16, Deck::kSub, 0), "a scuzzer");
        }
        world.discover("@" + type);
        const auto goods = world.products();
        check(
            std::any_of(goods.begin(), goods.end(), [&](const Product& g) { return g.content == type && g.price > 0; }),
            "its plan is for sale");
        world.buffer.push_back({"hard_plan_crate", type, 0, 0, Deck::kSub, 0});
        check(world.unpack(world.buffer.size() - 1, hotel.x, hotel.y, Deck::kMid, 0), "and set down");
        const auto built = [&] { return world.count(type) == 1; };
        check(step_until(world, 9000, built), "built and counted");

        size_t at = 0;
        while (at + 1 < world.rooms().size() && world.rooms()[at].at.type != type) ++at;
        Guest who;
        who.race = "gem_slug";  // the motel does nothing for its sleep
        who.needs.fill(kNeedMost);
        who.needs[kSleep] = 1000;
        who.at = {{14, 20}};
        world.add_peep(who);
        const int number = world.peeps().back().number;
        const int money = world.peep(number)->money;
        const auto in = [&] {
            const Peep* p = world.peep(number);
            return p && p->job == Peep::Job::kUse && p->target == static_cast<int>(at) && p->place >= 0;
        };
        check(step_until(world, 1800, in), "the guest is in");
        check(world.peep(number)->place < World::compartments(type), "behind one of its windows");
        const std::vector<Occupancy> shown = occupancies(world, 1, Deck::kMid);
        check(shown.size() == 1 && shown[0].lit != 0, "which lights up");

        Bytes saved;
        Archive out(saved);
        world.archive(out);
        World loaded(game_dir + "/app", 2, start);
        Reader reader(saved);
        Archive back(reader);
        loaded.archive(back);
        check(loaded.count(type) == 1 && loaded.sleeper(at, world.peep(number)->place) == number,
              "a saved game keeps the hotel and its guest");

        check(step_until(world, 1800, [&] { return world.peep(number)->job != Peep::Job::kUse; }), "and out");
        check(world.peep(number)->needs[kSleep] > 3000 && world.peep(number)->money < money, "rested and paid");
    }
}

RE_TEST_DATA(mission_2_lavotron_lamp) {
    World world(game_dir + "/app", 2, fun_deck(game_dir, {{"lavotron", 2, 4, Deck::kMid, 0}}));
    const int number = fun_guest(world, kToilet);
    const auto lit = [&] {
        for (const Deck deck : {Deck::kSub, Deck::kMid})
            for (const Occupancy& o : occupancies(world, 0, deck))
                if (o.lit) return true;
        return false;
    };
    check(!lit(), "vacant");
    check(step_until(world, 1200, lit), "engaged");
    check(world.peep(number)->job == Peep::Job::kUse, "with somebody in");
    check(step_until(world, 600, [&] { return world.peep(number)->job != Peep::Job::kUse; }), "done");
    check(!lit(), "vacant again");
}

// The names the scripts and trader lists give rooms and pieces are read as the engine's.
RE_TEST(script_room_names) {
    check(engine_name("One_Star_Hotel") == "hotel_one", "the motel");
    check(engine_name("general_store_count") == "shop_general_count", "a counter");
    check(engine_name("music_shop") == "shop_music", "the music shop");
    check(engine_name("two_star_hotel") == "hotel_two", "the two star hotel");
    check(engine_name("Three_Star_Hotel_Count") == "hotel_three_count", "the three star hotel's counter");
    check(engine_name("Bench") == "lab_bench" && engine_name("lamp") == "plaza_lamp", "the bench and the lamp");
    check(engine_name("bench_count") == "lab_bench_count", "the benches' counter");
    check(engine_name("Spoodian_Bar") == "rough_bar_bar", "the counter of a bar");
    check(tech_name("spoodian_bar") == "rough_bar_bar", "and the one in an old saved game");
    check(engine_name("plaza_bench") == "plaza_bench", "the other bench");
    check(engine_name("hard_plan_crate") == "hard_plan_crate", "any other word");
    // interface.txt calls them by the script names.
    check(text_key("hotel_three") == "threestarhotel" && text_key("shop_general") == "generalstore", "their text keys");
    check(text_key("plaza_lamp") == "lamp" && text_key("love_nest") == "lovenest", "and the pieces'");
    check(text_key("lab_bench") == "bench", "the lab bench is the text files' bench");
}

// Mission 5: the opponent sets the plan of its motel down, unpacks it and counts motels.
RE_TEST_DATA(mission_5_opponent_names_its_motel) {
    size_t placed = 0, counted = 0;
    for (const ScriptBlock& block : load_mission_script(game_dir + "/app", 5, {}, 2)) {
        for (const Words& w : block.commands)
            if (w.size() > 6 && w[0] == "placeportable" && w[1] == "hard_plan_crate" && w[6] == "hotel_one") ++placed;
        for (const Words& w : block.conditions) counted += w[0] == "hotel_one_count";
    }
    check(placed > 0 && counted > 0, std::to_string(placed) + " crates, " + std::to_string(counted) + " counts");
}

// Every line of the four lists of mission 2's traders can be offered, the plans of the entertainment deck and the goods
// for its rooms included.
RE_TEST_DATA(mission_2_traders_offer_all_their_goods) {
    const std::string dir = game_dir + "/app";
    const World world(dir, 2, load_mission(dir, 2));
    for (const char* list : {"arona0201.csv", "arona0202.csv", "arona0203.csv", "arona0204.csv"}) {
        const Bytes bytes = read_file(dir + "/missions/02/" + list);
        const std::string text(bytes.begin(), bytes.end());
        size_t lines = 0;
        bool goods = false;
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size());
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            const size_t comma = line.find(','), next = line.find(',', comma + 1);
            const std::string type = line.substr(0, comma);
            if (goods && !type.empty() && type != "\r") {
                const std::string content = line.substr(comma + 1, next - comma - 1);
                ++lines;
                check(MissionRun::of_use(world, type, content) &&
                          world.list_price(type, type == "scutter_crate" ? "1" : content) > 0,
                      std::string(list) + " offers " + type + " " + content);
            }
            goods = goods || type == "type";
        }
        check(lines > 0, std::string(list) + " has goods");
    }
}

// Every furniture plan any trader list sells arrives under a name the engine knows: a piece that stands at once, or a
// fitting the rooms then offer. The ones in kNoPiece the engine does not have yet.
RE_TEST_DATA(traders_furniture_plans_can_be_set_down) {
    const std::string dir = game_dir + "/app";
    const std::set<std::string> kNoPiece{"clock",    "lavalamp", "machine_that_goes_ping",
                                         "plantpot", "teevee",   "waiting_chair"};
    std::set<std::string> sold;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir + "/missions")) {
        if (entry.path().extension() != ".csv" && entry.path().extension() != ".CSV") continue;
        const Bytes bytes = read_file(entry.path().string());
        std::string text(bytes.begin(), bytes.end());
        for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size());
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            if (line.compare(0, 21, "furniture_plan_crate,") != 0) continue;
            sold.insert(line.substr(21, line.find_first_of(",\r", 21) - 21));
        }
    }
    check(sold.count("bench") && sold.count("lamp"), "the lists sell a lab bench and a lamp");
    std::set<std::string> fittings;
    for (const char* room : {"berth", "brig", "sick_bay", "laboratory", "love_nest", "rough_bar", "cocktail_bar",
                             "beer_bar", "slugpartment"})
        for (const std::string& piece : room_furniture(room)) fittings.insert(piece);
    const World start(dir, 2, load_mission(dir, 2));
    for (const std::string& name : sold) {
        if (kNoPiece.count(name)) continue;
        const std::string piece = engine_name(name);
        World world = start;
        world.buffer.assign(1, {"furniture_plan_crate", piece, 0, 0, Deck::kSub, 0});
        bool down = false;
        for (int x = 0; x < 60 && !down; ++x)
            for (int y = 4; y < 12 && !down; ++y) down = world.unpack(size_t{0}, x, y, Deck::kSub, 0);
        check(down, name + " is unpacked");
        if (room_known(piece))
            check(world.count(piece) == start.count(piece) + 1, name + " stands");
        else
            check(fittings.count(piece) && world.can_furnish(piece), name + " can be put into a room");
    }
}

// Every room plan any trader list sells is offered, also where the list writes the name with a blank. The ones in
// kNoRoom the engine does not have.
RE_TEST_DATA(traders_room_plans_are_offered) {
    // The *_bar_bar ones are counters that a list writes as a room.
    const std::set<std::string> kNoRoom{"army_surplus",  "beer_bar_bar",    "cocktail_bar_bar",
                                        "computer_shop", "curio_gift_shop", "fighting_pit",
                                        "gyro",          "rough_bar_bar",   "sports_shop"};
    std::set<std::string> sold, unknown;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(game_dir + "/app/missions")) {
        if (entry.path().extension() != ".csv" && entry.path().extension() != ".CSV") continue;
        const Bytes bytes = read_file(entry.path().string());
        const std::string text(bytes.begin(), bytes.end());
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size());
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            if (line.compare(0, 16, "hard_plan_crate,") != 0) continue;
            sold.insert(line.substr(16, line.find_first_of(",\r", 16) - 16));
        }
    }
    check(sold.count("viewing gallery") == 1, "a list writes the gallery with a blank");
    const World world(game_dir + "/app", 2, load_mission(game_dir + "/app", 2));
    for (const std::string& ware : sold)
        if (!MissionRun::of_use(world, "hard_plan_crate", listed_name(ware))) unknown.insert(ware);
    std::string names;
    for (const std::string& ware : unknown) names += " '" + ware + "'";
    check(unknown == kNoRoom, "not offered:" + names);
}

// Every technology any trader list sells is offered, priced and named as the original has it; the ones in kNoTech are
// not in the technology tree: an empty one and, in one list of missions/00, names of rooms.
RE_TEST_DATA(traders_technology_plans_are_offered) {
    const std::string dir = game_dir + "/app";
    const std::set<std::string> kNoTech{"",
                                        "army_surplus",
                                        "berth",
                                        "computer_shop",
                                        "curio_gift_shop",
                                        "general_store",
                                        "gunner",
                                        "holosuite",
                                        "music_shop",
                                        "one_star_hotel",
                                        "port",
                                        "securitycontrol",
                                        "slugpartment",
                                        "sports_shop",
                                        "three_star_hotel",
                                        "two_star_hotel",
                                        "viewing_gallery"};
    std::set<std::string> sold;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir + "/missions")) {
        if (entry.path().extension() != ".csv" && entry.path().extension() != ".CSV") continue;
        const Bytes bytes = read_file(entry.path().string());
        const std::string text(bytes.begin(), bytes.end());
        for (size_t at = 0; at < text.size();) {
            const size_t end = std::min(text.find('\n', at), text.size());
            const std::string line = text.substr(at, end - at);
            at = end + 1;
            if (line.compare(0, 17, "technology_crate,") != 0) continue;
            sold.insert(script_word(line.substr(17, line.find_first_of(",\r", 17) - 17)));
        }
    }
    const World world(dir, 2, load_mission(dir, 2));
    Texts texts(dir, "English");
    std::string unknown, unnamed;
    std::set<std::string> left_out;
    for (const std::string& tech : sold) {
        if (!MissionRun::of_use(world, "technology_crate", "@" + tech)) {
            left_out.insert(tech);
            unknown += " '" + tech + "'";
            continue;
        }
        std::string spelled = tech;
        std::replace(spelled.begin(), spelled.end(), '_', ' ');
        if (texts.tech_title(tech) == spelled) unnamed += " '" + tech + "'";
    }
    check(unnamed.empty(), "without a name in interface.txt:" + unnamed);
    check(left_out == kNoTech, "not offered:" + unknown);
    const auto price = [&](const char* tech) { return world.list_price("technology_crate", tech); };
    check(price("@vendor") == world.list_price("hard_plan_crate", "vendor"), "a room costs what its plan costs");
    check(price("@gallery") == 10000, "the gallery under the tree's name");
    check(price("@lab_bench") == world.list_price("furniture_plan_crate", "lab_bench"), "a piece of furniture too");
    check(price("@scutter_level2") == 1000, "a droid like its crate");
    check(price("@rough_bar_bar") == world.list_price("furniture_plan_crate", "spoodian_bar"), "a bar of a race");
    check(price("@slug_bar_bar") > 0 && price("@slug_bar_table") > 0, "not in the tech file, in the tree");
    check(price("@industrial") == world.list_price("technology_crate", "@ore"), "goods at the price of technology");
}

// Key 2 goes to the entertainment deck while it is open, and a saved game stays there.
RE_TEST_DATA(mission_2_decks_in_view) {
    StationPlay station(game_dir + "/app", 2);
    station.key('2');
    check(station.deck == Deck::kMid, "up");
    const auto loaded = StationPlay::load(game_dir + "/app", station.save());
    check(loaded->deck == Deck::kMid, "still up after loading");
    station.key('1');
    station.world.lock(Deck::kMid, true);
    station.key('2');
    check(station.deck == Deck::kSub, "not to a closed deck");
}

// Mission 3, a trading post: the star dock, a Targ at the comsensor, merchants' ships and a factory, until 100000 are
// in store.
RE_TEST_DATA(mission_3_is_won) {
    Play play(game_dir, false, 3);
    play.run();
    const World& world = play.world;
    check(play.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    check(play.script.result_key() == "lev03_win02", play.script.result_key());
    check(world.energy.stored >= 100000 - 50, "energy " + std::to_string(world.energy.stored));
    check(world.count("dry_dock") == 1 && world.count("workshop") == 1, "the dock and the factory stand");
    check(play.player.bought > 50 && play.player.sold > 100 && play.player.sold > play.player.bought,
          "more is sold than was bought, the rest comes from the factory: " + std::to_string(play.player.bought) +
              " bought, " + std::to_string(play.player.sold) + " sold");
    std::printf("  round %d, energy %d\n", world.round(), world.energy.stored);
}

// Mission 4, a prison: a hundred convicts serve their sentence, while assassins and saboteurs drop by.
RE_TEST_DATA(mission_4_is_won) {
    Play play(game_dir, false, 11);
    play.run();
    const World& world = play.world;
    std::printf("  round %d, energy %d, %d served, %d escaped, %d dead, %zu peeps\n", world.round(),
                world.energy.stored, world.rehabilitated(), world.escaped(6), world.deaths(6), world.peeps().size());
    check(play.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    check(play.script.result_key() == "lev11_win01", play.script.result_key());
    check(world.rehabilitated() >= 100 && world.escaped(6) < 10 && world.deaths(6) < 10, "within the limits");
}

RE_TEST_DATA(mission_4_goes_on_from_saved_games) {
    Play play(game_dir, false, 11);
    play.reload_every = 300;
    play.run();
    check(play.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    check(play.reloads > 20 && play.same, "every one of them holds everything");
}

// With one cell for all of them the convicts leave as they came.
RE_TEST_DATA(mission_4_is_lost_by_escapes) {
    Play play(game_dir, false, 11);
    play.player.lenient = true;
    play.run();
    std::printf("  round %d, %d escaped, %d dead\n", play.world.round(), play.world.escaped(6), play.world.deaths(6));
    check(play.script.result() == MissionRun::Result::kLost, "lost: " + play.progress());
    check(play.world.escaped(6) + play.world.deaths(6) >= 10, play.script.result_key());
}

namespace {

// The station of mission 3 with its rooms standing, a salt hog in the player's pay and a Targ as asked. No script runs
// its course here but what a test lets run.
struct Post {
    explicit Post(const std::string& game_dir, bool hired_targ = true)
        : dir(game_dir + "/app"),
          start(Play::without_crates(load_mission(dir, 3))),
          world(dir, 3, start),
          script(dir, 3) {
        for (const RoomPlacement& room :
             {RoomPlacement{"collector", 1, 22}, RoomPlacement{"port", 9, 24}, RoomPlacement{"satcom", 2, 16},
              RoomPlacement{"dry_dock", 1, 1}, RoomPlacement{"workshop", 8, 12}})
            world.add_room(room, room_footprint(room));
        world.energy.stored = 30000;
        for (const char* race : {"salt_hog", "targ"}) {
            Guest guest;
            guest.race = race;
            guest.resident = hired_targ || guest.race == "salt_hog";
            guest.talent = {2, 2, 2};
            world.add_peep(guest);
        }
    }

    size_t room(const std::string& type) const {
        size_t i = 0;
        while (world.rooms().at(i).at.type != type) ++i;
        return i;
    }
    // Rounds with every message answered yes but a trader's, until done() or the time is up.
    template <class Done>
    bool run(int rounds, Done done) {
        for (int i = 0; i < rounds && !done(); ++i) {
            world.step();
            script.step(world);
            while (script.shown() && !script.shown()->trade) script.tick(world);
        }
        return done();
    }

    const std::string dir;
    const MissionStart start;
    World world;
    MissionRun script;
};

}  // namespace

// The factory takes the price when the order is given, the salt hog makes the crate and puts it beside the machine;
// an order taken back is paid back.
RE_TEST_DATA(mission_3_factory_makes_what_is_ordered) {
    Post post(game_dir);
    World& world = post.world;
    const size_t factory = post.room("workshop");
    check(world.list_price("luxury_item_crate", "") == 1000 && world.list_price("food_supply_crate", "") == 250,
          "the goods have the prices of the tuning file");
    check(!world.produce(post.room("port"), "luxury_item_crate", ""), "only a factory makes things");
    check(!world.produce(factory, "hard_plan_crate", "recycler"), "not the plan of a room it does not know");
    check(world.produce(factory, "luxury_item_crate", "") && world.energy.stored == 30000 - 650, "65 per cent");
    check(world.produce(factory, "ore_crate", "") && world.cancel_product(factory), "taken back");
    check(world.energy.stored == 30000 - 650 && world.rooms()[factory].queue.size() == 1, "and paid back");
    for (size_t i = 1; i < kFactoryQueue; ++i) world.produce(factory, "ore_crate", "");
    check(world.rooms()[factory].queue.size() == kFactoryQueue && !world.produce(factory, "ore_crate", ""),
          "nine orders at most");
    while (world.rooms()[factory].queue.size() > 1) world.cancel_product(factory);
    check(post.run(600 * World::kRoundsPerSecond, [&] { return world.cargo("luxury_item_crate") == 1; }),
          "the crate is made");
    check(world.rooms()[factory].queue.empty() && world.rooms()[factory].labour == 0, "and the queue is empty");
}

// Merchants come only to a station with a Targ at its comsensor. They pay well for what they are short of, and take no
// more of it than they want.
RE_TEST_DATA(mission_3_merchants_buy_at_the_star_dock) {
    Post post(game_dir);
    World& world = post.world;
    // The Greys are the first: they want luxury goods, and pay 75 + 50 per cent of 1000 for them.
    const auto grey = [&] {
        return post.script.trade() && post.script.trade()->merchant && post.script.shown() != nullptr;
    };
    check(post.run(900 * World::kRoundsPerSecond, grey), "a ship docks");
    if (!post.script.trade()) return;
    post.script.tick(world);
    size_t luxury = 0;
    const std::vector<Goods>& goods = post.script.trade()->goods;
    while (luxury < goods.size() && goods[luxury].type != "luxury_item_crate") ++luxury;
    check(luxury < goods.size(), "what it only buys is listed");
    if (luxury == goods.size()) return;
    check(goods[luxury].stock == 0 && goods[luxury].wanted >= 5 && post.script.offer(luxury) == 1250,
          "offer " + std::to_string(post.script.offer(luxury)));
    world.add_portable({"luxury_item_crate", "", 8, 10, Deck::kSub, 0});
    const int energy = world.energy.stored, cash = post.script.trade()->cash;
    check(post.script.sell(world, luxury), "sold");
    check(world.energy.stored == energy + 1250 && post.script.trade()->cash == cash - 1250, "for its price");
    check(!post.script.sell(world, luxury), "nothing left to sell");

    Post empty(game_dir, false);
    check(!empty.run(1800 * World::kRoundsPerSecond,
                     [&] { return empty.script.trade() && empty.script.trade()->merchant; }),
          "without a Targ at the comsensor no ship comes");
    check(!empty.world.trading_port(), "the port is not open");
}

// A ship that finds no star dock turns round, and one line says it was there. The same goes for one whose call nobody
// has answered when the dock goes.
RE_TEST_DATA(mission_3_ships_without_a_port_are_announced) {
    Post empty(game_dir, false);
    const auto line = [&] {
        return empty.script.shown() && empty.script.shown()->keys == std::vector<std::string>{"trade_shipdetected"};
    };
    bool told = false;
    for (int i = 0; i < 1800 * World::kRoundsPerSecond && !told; ++i) {
        empty.world.step();
        empty.script.step(empty.world);
        told = line();
        while (!told && empty.script.shown()) empty.script.tick(empty.world);
    }
    check(told && !empty.script.trade(), "it says so and stays away");
    check(!Texts(empty.dir, "English").get("trade_shipdetected").empty(), "with the game's own words");
}

// What is bought goes into the cargo hold, and is sold out of it again. The script counts it all the same.
RE_TEST_DATA(mission_3_trades_from_the_cargo_hold) {
    Post post(game_dir);
    World& world = post.world;
    const RoomPlacement at{"cargo_bay", 20, 0, Deck::kSub, 0};  // the first segment is full
    world.add_room(at, room_footprint(at));
    check(world.recycle_value("hard_plan_crate", "cargo_bay") == 1250, "its plan");
    world.energy.stored = 200000;
    check(post.run(900 * World::kRoundsPerSecond, [&] { return post.script.trade() && post.script.shown(); }), "trade");
    if (!post.script.trade()) return;
    post.script.tick(world);
    const std::vector<Goods>& goods = post.script.trade()->goods;
    size_t item = 0;
    while (item < goods.size() && !goods[item].stock) ++item;
    check(item < goods.size(), "something to buy");
    if (item == goods.size()) return;
    const auto stored = [&] { return world.rooms().back().at.cargo.size(); };
    const size_t before = stored(), floor = world.portables.size();
    const int count = world.cargo(goods[item].type, goods[item].content);
    check(post.script.buy(world, item), "bought");
    check(stored() == before + 1 && world.portables.size() == floor, "into the hold");
    check(world.cargo(goods[item].type, goods[item].content) == count + 1, "counted");
    check(post.script.sell(world, item) && world.cargo(goods[item].type, goods[item].content) == count, "sold");
}

// A plan of technology bought from a trader lies in the hold like any crate and teaches what it names.
RE_TEST_DATA(mission_3_buys_a_technology_from_a_trader) {
    Post post(game_dir);
    World& world = post.world;
    const RoomPlacement at{"cargo_bay", 20, 0, Deck::kSub, 0};
    world.add_room(at, room_footprint(at));
    world.energy.stored = 200000;
    const auto found = [&]() -> int {
        if (!post.script.trade()) return -1;
        const std::vector<Goods>& goods = post.script.trade()->goods;
        for (size_t i = 0; i < goods.size(); ++i)
            if (goods[i].type == "technology_crate" && goods[i].stock) return static_cast<int>(i);
        return -1;
    };
    check(post.run(3600 * World::kRoundsPerSecond, [&] { return found() >= 0; }), "a trader with a technology");
    if (found() < 0) return;
    const size_t item = static_cast<size_t>(found());
    const std::string content = post.script.trade()->goods[item].content;
    check(post.script.buy(world, item), "bought " + content);
    check(world.cargo("technology_crate", content) == 1, "in the hold");
    PortablePlacement crate;
    crate.type = "technology_crate", crate.content = content;
    const std::string lesson = world.lesson(crate);
    check(!lesson.empty(), "the analyser would take it: " + lesson);
    world.buffer.assign(1, crate);
    check(world.unpack(size_t{0}, 12, 8, Deck::kSub, 0) && world.knows(content), "unpacked, it is known");
}

// A plan that rots before its room stands: the script sends another one the first time, and the second time it is over.
RE_TEST_DATA(mission_3_is_lost_with_a_rotten_plan) {
    const std::string dir = game_dir + "/app";
    MissionStart start = Play::without_crates(load_mission(dir, 3));
    start.rooms.clear();
    World world(dir, 3, start);
    MissionRun script(dir, 3);
    const auto run = [&](int rounds) {
        for (int i = 0; i < rounds && script.result() == MissionRun::Result::kRunning; ++i) {
            world.step();
            script.step(world);
            while (script.shown()) script.tick(world);
        }
    };
    const auto rot = [&] {
        for (PortablePlacement& p : world.portables)
            if (p.content == "satcom") p.rot = 0.999f;
        run(20 * World::kRoundsPerSecond);
    };
    world.add_portable({"hard_plan_crate", "satcom", 8, 10, Deck::kSub, 0});
    run(60);
    check(script.variable("satcomdelivered") == 1, "the plan is there");
    rot();
    check(world.cargo("damaged_goods_crate") >= 1 && script.variable("satcomdelivered") == 2, "rotten");
    check(world.cargo("hard_plan_crate", "satcom") == 1, "and another one sent");
    check(script.result() == MissionRun::Result::kRunning, "the mission goes on");
    rot();
    run(60 * World::kRoundsPerSecond);
    check(script.result() == MissionRun::Result::kLost, "until that one rots too");
}

// The script opens the segments on both sides of the first one, and they can both be the player's.
RE_TEST_DATA(mission_3_offers_both_neighbours) {
    Post post(game_dir);
    World& world = post.world;
    check(post.run(600 * World::kRoundsPerSecond,
                   [&] { return world.can_open(Deck::kSub, 1) && world.can_open(Deck::kSub, -1); }),
          "offered");
    check(world.open_segment(Deck::kSub, -1) && world.open_segment(Deck::kSub, 1) && world.segments() == 3,
          "both opened");
    check(world.segment_numbered(7) == -1 && world.segment_numbered(9) == 1, "7 and 9 for the script");
}

// Arona's loan: 20000 for a call that is accepted, 25000 back once the money is there.
RE_TEST_DATA(mission_3_loan_is_taken_and_repaid) {
    Post post(game_dir);
    World& world = post.world;
    const auto second = World::kRoundsPerSecond;
    // The collector's gift first, and somebody through the port: the bank waits for both.
    check(post.run(900 * second, [&] { return world.energy.stored > 45000 && world.arrived() > 0; }), "arrivals");
    world.energy.stored = 1000;
    check(post.run(900 * second, [&] { return post.script.variable("loaned") == 1; }), "the loan is offered and taken");
    check(world.energy.stored >= 20000, "energy " + std::to_string(world.energy.stored));
    // With more than 50000 in store Arona wants it back at once.
    world.energy.stored = 60000;
    check(post.run(900 * second, [&] { return post.script.variable("loaned") == 0; }), "and paid back");
    check(world.energy.stored < 40000, "25000 for 20000: " + std::to_string(world.energy.stored));
    check(post.script.result() == MissionRun::Result::kRunning, "the mission goes on");
}

// Mission 3 saved and loaded again and again ends the same, with its factory's queue and a ship in the dock.
RE_TEST_DATA(mission_3_goes_on_from_saved_games) {
    Play through(game_dir, false, 3), saved(game_dir, false, 3);
    saved.reload_every = 97;
    constexpr int kRounds = 900 * World::kRoundsPerSecond;
    through.most_rounds = saved.most_rounds = kRounds;
    through.run();
    saved.run();
    check(saved.reloads > 50 && saved.same, "loaded " + std::to_string(saved.reloads) + " times");
    check(saved.state() == through.state(), "the same station after a quarter of an hour");
}

// Mission 6 (folder 05): the opponent's base stands in the segment beside the player's and pays its own upkeep.
RE_TEST_DATA(mission_6_opponent_stands_in_its_segment) {
    const std::string dir = game_dir + "/app";
    World world(dir, 5, Play::without_crates(load_mission(dir, 5)));
    MissionRun script(dir, 5);
    check(script.opponents().size() == 1, "one opponent");
    const MissionRun& other = *script.opponents()[0];
    const World& theirs = other.station();
    check(other.race() == "turakken", other.race());
    check(world.first_segment() == 4 && theirs.first_segment() == 5, "segments 4 and 5");
    check(theirs.count("collector") == 1 && theirs.count("collector_node") == 1, "its base");
    check(world.rooms().empty(), "the player has none yet");
    const int own = world.energy.stored;
    const auto play = [&](int minutes) {
        for (int round = 0; round < minutes * 60 * World::kRoundsPerSecond; ++round) {
            world.step();
            script.step(world);
        }
        return theirs.energy.stored;
    };
    const int early = play(1), late = play(19);
    check(early > 45000 && early <= 50000, "its script sets its energy: " + std::to_string(early));
    check(late < early && late > 0, "its energy node is paid from its own store: " + std::to_string(late));
    check(world.energy.stored == own, "not from the player's");
    check(!world.can_open(Deck::kSub, 1) && world.can_open(Deck::kSub, -1), "5 is taken, 3 is to be had");
}

// Left alone it builds, hires and takes a second segment, with dice of its own: the same every time. Its script sets
// it going and unlocks its neighbours when the player is through the first task (":Bio400"), nothing else is done.
RE_TEST_DATA(mission_6_opponent_builds_hires_and_expands) {
    const std::string dir = game_dir + "/app";
    const auto run = [&](int minutes) {
        World world(dir, 5, Play::without_crates(load_mission(dir, 5)));
        MissionRun script(dir, 5);
        const World& theirs = script.opponents()[0]->station();
        std::string report;
        int segment = 0;
        for (int round = 1; round <= minutes * 60 * World::kRoundsPerSecond; ++round) {
            world.step();
            script.step(world);
            if (round == 1) script.trigger(world, ":bio400");
            if (!segment && theirs.segments() > 1) segment = round;
            if (round % (10 * 60 * World::kRoundsPerSecond)) continue;
            const auto hired =
                std::count_if(theirs.peeps().begin(), theirs.peeps().end(), [](const Peep& p) { return p.resident; });
            report += "minute " + std::to_string(round / (60 * World::kRoundsPerSecond)) + ": energy " +
                      std::to_string(theirs.energy.stored) + ", segments " + std::to_string(theirs.segments()) +
                      " (second at round " + std::to_string(segment) + "), hired " + std::to_string(hired) +
                      ", scuzzers " + std::to_string(theirs.scutter_count()) + ", visitors " +
                      std::to_string(theirs.peeps().size()) + ", rooms";
            for (const Room& r : theirs.rooms()) report += " " + r.at.type + (r.built() ? "" : "*");
            report += "; on the floor";
            for (const PortablePlacement& c : theirs.portables)
                if (c.type != "junk")
                    report += " " + c.type + ":" + c.content + "@" + std::to_string(static_cast<int>(c.deck));
            report += "\n";
        }
        std::fprintf(stderr, "%s", report.c_str());
        check(theirs.rooms().size() > 6, "it builds rooms: " + report);
        check(std::any_of(theirs.peeps().begin(), theirs.peeps().end(), [](const Peep& p) { return p.resident; }),
              "it hires: " + report);
        check(theirs.segments() > 1, "it takes a second segment: " + report);
        check(theirs.count("love_nest") > 0, "it furnishes a love nest: " + report);
        check(world.segments() == 1 && world.rooms().empty(), "the player's part is left alone");
        return report;
    };
    check(run(30) == run(30), "the same every time");
}

// Mission 9, folder 08: the rent counts down ten steps and is due then; without the energy for it the mission is lost.
RE_TEST_DATA(mission_9_is_lost_by_unpaid_rent) {
    const std::string dir = game_dir + "/app";
    World world(dir, 8, Play::without_crates(load_mission(dir, 8)));
    MissionRun script(dir, 8);
    int round = 0;
    for (; round < 6000 && script.result() == MissionRun::Result::kRunning; ++round) {
        world.step();
        script.step(world);
    }
    check(script.result() == MissionRun::Result::kLost && script.result_key() == "lev08_lose01",
          "lost on the rent: round " + std::to_string(round) + " " + script.result_key());
    check(round > 1500, "not before the ten steps are over: " + std::to_string(round));
}

// An opponent that cannot pay its rent is out, and the last administrator wins.
RE_TEST_DATA(mission_9_is_won_when_the_opponents_cannot_pay) {
    const std::string dir = game_dir + "/app";
    World world(dir, 8, Play::without_crates(load_mission(dir, 8)));
    MissionRun script(dir, 8);
    check(script.opponents().size() == 3, "three opponents");
    for (int round = 0; round < 6000 && script.result() == MissionRun::Result::kRunning; ++round) {
        for (const auto& other : script.opponents()) other->station().energy.stored = 0;
        world.energy.stored = 50000;
        world.step();
        script.step(world);
    }
    for (int k = 1; k < 4; ++k) check(script.war().is_out(k), "opponent " + std::to_string(k) + " is out");
    check(script.result() == MissionRun::Result::kWon && script.result_key() == "lev08_win01",
          "the last one wins: " + script.result_key());
}

// Mission 10, folder 09. The third opponent sits right behind the seam opposite the start, where the numbers of the
// player's segments go from 7 to -8: its bulkhead is broken open and its segment taken like any other.
RE_TEST_DATA(mission_10_takes_a_segment_across_the_seam) {
    const std::string dir = game_dir + "/app";
    World world(dir, 9, Play::without_crates(load_mission(dir, 9)));
    MissionRun script(dir, 9);
    check(script.opponents().size() == 3, "three opponents");
    world.step(), script.step(world);
    world.energy.stored = 1000000;
    for (int n = 1; n < 4; ++n) check(world.open_segment(Deck::kSub, n), "segment " + std::to_string(n));
    World& second = script.opponents()[0]->station();
    second.cede(Deck::kSub, second.segment_numbered(4), world);
    world.step(), script.step(world);
    for (int n = 5; n < 8; ++n) check(world.open_segment(Deck::kSub, n), "segment " + std::to_string(n));
    check(world.span(Deck::kSub).end() == 8 && world.neighbour(Deck::kSub, 8) > 0,
          "the third opponent behind the seam");
    check(world.locks(Deck::kSub, 8) == std::vector<Lock>{Lock::kUnlock}, "a friend's door");
    check(world.can_open(Deck::kSub, -1), "the other way round is open");
    const auto holders = [&] {
        std::string out;
        for (int n = 0; n < 16; ++n) out += std::to_string(world.neighbour(Deck::kSub, n) + 1);
        return out;
    };
    world.step(), script.step(world);
    const int third = world.neighbour(Deck::kSub, 8);
    World& theirs = script.part(third);
    std::string wanted = holders();
    check(wanted.substr(0, 8) == "11111111" && wanted[8] == static_cast<char>('1' + third), "before: " + wanted);

    script.set_foe(world, third, true);
    world.step(), script.step(world);
    check(world.locks(Deck::kSub, 8) == std::vector<Lock>{Lock::kBreach}, "a foe's can be broken open");
    world.buffer.assign(1, {"scutter_crate", kPoliceScutter, 0, 0, Deck::kSub, 0});
    for (int x = 7 * kSegmentCellsAlong + 2; x < 8 * kSegmentCellsAlong && !world.buffer.empty(); ++x)
        world.unpack(0, x, 16, Deck::kSub, 0);
    check(world.police_count() == 1, "a security scuzzer at the seam");
    const auto work = [&](Lock what) {
        if (!world.order_lock(8, Deck::kSub, what)) return false;
        for (int round = 0; round < 10 * 60 * World::kRoundsPerSecond && world.lock_order(); ++round)
            world.step(), script.step(world);
        return !world.lock_order();
    };
    check(work(Lock::kBreach) && world.open_to(Deck::kSub, 8) && world.span(Deck::kSub).broken == 2, "broken open");

    // A fighter goes over and lands just behind the door.
    Guest guest;
    guest.race = "gor", guest.resident = true, guest.at = {7 * kSegmentCellsAlong + 12, 16};
    world.add_peep(guest);
    const int gor = world.peeps().back().number;
    check(world.send_over(gor, theirs, 8) && theirs.peeps().back().side == theirs.side_for(0), "an intruder there");
    check(segment_on_ring(theirs.first_segment() + segment_of(theirs.peeps().back().x) - world.first_segment()) == -8,
          "in the segment behind the seam");

    const size_t rooms = theirs.rooms().size();
    const int had = theirs.span(Deck::kSub).count;
    check(rooms > 0 && work(Lock::kCapture), "taken");
    const Span& own = world.span(Deck::kSub);
    check(own.first == 0 && own.count == 9 && own.has(-8) && theirs.span(Deck::kSub).count == had - 1,
          "the segment changes hands");
    wanted[8] = '1';
    check(holders() == wanted, "all sixteen: " + holders() + " for " + wanted);
    for (int k = 0; k < script.players(); ++k)
        for (int n = 0; n < 16; ++n) {
            const World& of = script.part(k);
            check(of.span(Deck::kSub).has(of.segment_numbered(world.first_segment() + n)) ==
                      (wanted[static_cast<size_t>(n)] == static_cast<char>('1' + k)),
                  "player " + std::to_string(k) + " and segment " + std::to_string(n));
        }
    check(
        std::any_of(world.rooms().begin(), world.rooms().end(), [](const Room& r) { return segment_of(r.at.x) == -8; }),
        "with the rooms in it");
    check(world.neighbour(Deck::kSub, 9) != 0 && world.beyond(Deck::kSub, 9), "and the next one lies behind it");
    for (int round = 0; round < 60 * World::kRoundsPerSecond; ++round) world.step(), script.step(world);
    // Furniture and penitents are counted as the peeps are.
    check(script.read(world, "love_chair_count") == 0 && script.read(world, "num_suited") == 0, "none yet");
}

// Every mission with computer administrators loads and runs.
RE_TEST_DATA(missions_with_computer_administrators_load) {
    const std::string dir = game_dir + "/app";
    for (const auto& [mission, others] : {std::pair{5, 1}, {6, 2}, {7, 1}, {8, 3}, {9, 3}, {34, 2}}) {
        World world(dir, mission, Play::without_crates(load_mission(dir, mission)));
        MissionRun script(dir, mission);
        for (int round = 0; round < 600; ++round) {
            world.step();
            script.step(world);
        }
        check(static_cast<int>(script.opponents().size()) == others,
              std::to_string(mission) + ": " + std::to_string(script.opponents().size()) + " opponents");
    }
}

namespace {

// Mission 6 (folder 05) with the player's means, without the interface: rooms stand where they fit, the land is
// brushed hot and wet, every food plant is marked, the bulkheads are bought as soon as the energy is there.
struct Farm {
    explicit Farm(const std::string& game_dir)
        : dir(game_dir + "/app"), world(dir, 5, Play::without_crates(load_mission(dir, 5))), script(dir, 5) {}

    bool place(const std::string& type) {
        RoomPlacement room;
        room.type = type;
        const bool wall = room_at_wall(type), berth = type == "berth";
        if (berth) room.along = room.across = 5;
        for (int y = 0; y < kSegmentCellsAcross; ++y)
            for (int x = world.span(Deck::kSub).first_cell() + 1; x < world.span(Deck::kSub).end_cell() - 1; ++x)
                for (int turn = 0; turn < 4; ++turn) {
                    room.x = x, room.y = y, room.quarter_turns = wall ? (y ? 2 : 0) : berth ? 0 : turn;
                    if (!world.can_place(room)) continue;
                    if (berth) {
                        room.fittings = {{"door", x + 2, y, 0}};
                        for (int i = 0; i < 5; ++i) room.fittings.push_back({"bunk", x + i, y + 4, 2});
                    }
                    world.add_room(room, room_footprint(room));
                    return true;
                }
        return false;
    }

    void brush(int quantity) {
        for (int x = world.span(Deck::kSub).first_cell() + 2; x < world.span(Deck::kSub).end_cell(); x += 4)
            for (int y = 2; y < kLandRows - 1; y += 4)
                world.land().command(x, y, static_cast<uint8_t>(quantity | 7 << 2 | 0x80));
    }

    // One round: messages are ticked, traders sent away.
    void step() {
        if (world.round() % (5 * World::kRoundsPerSecond) == 0) unpack_scuzzers();
        world.step();
        script.step(world);
        if (const Message* m = script.shown(); m && world.round() % World::kRoundsPerSecond == 0) {
            if (m->trade)
                script.cross(world);
            else
                script.tick(world);
        }
    }

    // Part 1 up to the point where the bio deck opens.
    void settle() {
        // The plans come as crates with the second message: nothing stands before it.
        for (int round = 0; script.variable("speech") < 2 && round < 120 * World::kRoundsPerSecond; ++round) step();
        for (const char* type : {"collector", "port", "collector_node", "charger", "berth", "vendor", "lavotron"})
            check(place(type), std::string("room for the ") + type);
        check(place("cargo_bay") && place("cargo_bay"), "two cargo holds");
        for (int round = 0; script.variable("speech") < 5 || script.variable("karmatimer") == 0; ++round) {
            if (round >= 600 * World::kRoundsPerSecond)
                return check(false, "the bio deck opens: speech " + std::to_string(script.variable("speech")));
            step();
        }
    }

    void unpack_scuzzers() {
        for (size_t i = world.portables.size(); i-- > 0;)
            if (world.portables[i].type == "scutter_crate" && world.portables[i].deck == Deck::kSub)
                world.unpack_standing(i, 0, 0, Deck::kSub, 0);
    }

    // Grows food until the script takes stage two, at most for the whole countdown.
    void farm() {
        for (int round = 0; script.variable("stage") < 2 && script.result() == MissionRun::Result::kRunning; ++round) {
            if (round >= 3 * 3600 * World::kRoundsPerSecond) return check(false, "stage two: " + report());
            if (round % (10 * World::kRoundsPerSecond) == 0 && round < 1200 * World::kRoundsPerSecond)
                brush(round % (20 * World::kRoundsPerSecond) ? 2 : 3);
            if (round % (5 * World::kRoundsPerSecond) == 0) {
                for (size_t i = 0; i < world.plants().size(); ++i)
                    if (!world.plants()[i].harvest && plant_yield(world.plants()[i].type)[0] &&
                        world.plants()[i].type < 18)
                        world.mark_harvest(i);
            }
            if (round % (300 * World::kRoundsPerSecond) == 0) std::fprintf(stderr, "%s\n", report().c_str());
            step();
        }
    }

    std::string report() const {
        int bio = 0;
        for (const PortablePlacement& p : world.portables) bio += p.deck == Deck::kBio;
        return "round " + std::to_string(world.round()) + ", energy " + std::to_string(world.energy.stored) +
               ", karmatimer " + std::to_string(script.variable("karmatimer")) + ", plants " +
               std::to_string(world.plants().size()) + ", food crates " +
               std::to_string(world.cargo("food_supply_crate")) + ", crates on the bio deck " + std::to_string(bio) +
               ", scuzzers " + std::to_string(world.scutter_count()) + ", residents " +
               std::to_string(world.resident_count());
    }

    std::string dir;
    World world;
    MissionRun script;
};

}  // namespace

// Fifty food crates in a hundred rotations, then segment 1 on all three decks before the opponent has segment 8.
RE_TEST_DATA(mission_6_is_won) {
    Farm farm(game_dir);
    farm.settle();
    farm.farm();
    check(farm.script.variable("cargomission") == 3, "the delivery is made: " + farm.report());
    World& world = farm.world;
    for (int round = 0; farm.script.result() == MissionRun::Result::kRunning; ++round) {
        if (round >= 3600 * World::kRoundsPerSecond) return check(false, "segment 1: " + farm.report());
        // Nine bulkheads of 20000 each: that they can be earned is the autopilot's to show, here the energy is there.
        for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
            for (int n = -1; n >= -3; --n) {
                world.energy.stored = std::max(world.energy.stored, world.segment_price());
                world.open_segment(deck, n);
            }
        farm.step();
    }
    check(farm.script.result() == MissionRun::Result::kWon, farm.script.result_key() + ", " + farm.report());
    check(farm.script.result_key() == "lev05_win01", farm.script.result_key());
}

// Nobody grows anything: the countdown runs out and the delivery is missed.
RE_TEST_DATA(mission_6_is_lost_by_a_missed_delivery) {
    Farm farm(game_dir);
    farm.settle();
    for (int round = 0; farm.script.result() == MissionRun::Result::kRunning; ++round) {
        if (round >= 3 * 3600 * World::kRoundsPerSecond) return check(false, "the countdown: " + farm.report());
        farm.step();
    }
    check(farm.script.result() == MissionRun::Result::kLost, farm.report());
    check(farm.script.variable("cargomission") == 2, "by the delivery: " + farm.report());
}
