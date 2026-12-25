// The tutorials played to their end with what a player has: the pointer and both buttons on the station as the window
// gets them. With STARTOPIA_SHOTS each new panel leaves a picture.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>
#include <set>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"
#include "gfx/raster.h"
#include "station_play.h"

using namespace startopia;
using re::test::check;

namespace {

struct Play {
    StationPlay station;
    Window window{"test", 640, 480, true};
    int tick = 0;
    std::string seen;  // the keys of the panels, in the order they came up
    std::string said;  // the keys of the messages

    Play(const std::string& game_dir, int mission) : station(game_dir + "/app", mission) {
        station.set_layout(make_layout(640, 480, 0, true, false));
        station.clock = 0;
        station.keys = CameraInput();
    }

    World& world() { return station.world; }
    const std::optional<Tutorial>& tutorial() { return station.script.tutorial(); }

    void run(int ticks) {
        for (const int end = tick + ticks; tick < end; ++tick) {
            station.clock = (tick + 0.5) / 24;
            station.run(window);
        }
        station.settle(*station.clock);
    }

    void left(int x, int y) {
        station.point(x, y);
        station.press();
        station.release();
        run(2);
    }
    void right(int x, int y) {
        station.point(x, y);
        station.cancel();
        run(2);
    }
    void left(const Rect& r) {
        const re::ViewRect v = station.layout().place(r);
        left(v.x + v.w / 2, v.y + v.h / 2);
    }
    // The window pixel of a cell of the sub deck.
    std::array<int, 2> at(float x, float y, float height = 0) {
        const auto p = screen_of(station.seen(), {x * kCellSize, y * kCellSize, -height});
        const Layout& l = station.layout();
        check(p.has_value(), "in front of the camera");
        return {static_cast<int>(l.x + (*p)[0] * l.scale), static_cast<int>(l.y + (*p)[1] * l.scale)};
    }

    void shot(const std::string& name) {
        const char* folder = std::getenv("STARTOPIA_SHOTS");
        if (!folder) return;
        Image out(kSceneWidth, kSceneHeight);
        compose(station.view(*station.clock, true), out);
        check(write_bmp(std::string(folder) + "/" + name + ".bmp", out), "write");
    }

    const PortablePlacement* crate(const std::string& type) {
        for (const PortablePlacement& p : world().portables)
            if (p.type == type) return &p;
        return nullptr;
    }

    // Holds the camera keys until the spot is well inside the picture, below the panel.
    std::array<int, 2> look_at(float x, float y, float height = 0) {
        for (int i = 0; i < 600; ++i) {
            const auto p = screen_of(station.seen(), {x * kCellSize, y * kCellSize, -height});
            const Layout& l = station.layout();
            if (p) {
                const std::array<int, 2> on{static_cast<int>(l.x + (*p)[0] * l.scale),
                                            static_cast<int>(l.y + (*p)[1] * l.scale)};
                if (on[0] > 100 && on[0] < 540 && on[1] > 190 && on[1] < 430) {
                    station.keys = CameraInput();
                    return on;
                }
            }
            const Camera& camera = station.seen();
            const auto middle = pick(camera, kSceneWidth / 2, kSceneHeight * 6 / 10);
            check(middle.has_value(), "the camera looks at the floor");
            const float dx = x * kCellSize - middle->x, dy = y * kCellSize - middle->y;
            const float angle = camera.yaw * 3.14159265f / 1024;
            const float ahead = -std::sin(angle) * dx - std::cos(angle) * dy,
                        aside = std::cos(angle) * dx - std::sin(angle) * dy;
            station.keys->forward = ahead > kCellSize, station.keys->back = ahead < -kCellSize;
            station.keys->right = aside > kCellSize, station.keys->left = aside < -kCellSize;
            run(2);
        }
        check(false, "the camera does not get there: " + progress());
        return {320, 300};
    }

    // A free cell in the picture, away from the panels at the edges. If none is in sight, the camera goes to the middle
    // of the deck.
    std::array<int, 2> free_cell(bool may_look = true) {
        for (int y = 12; y < 26; ++y)
            for (int x = 6; x < 14; ++x) {
                if (!screen_of(station.seen(), {(x + 0.5f) * kCellSize, (y + 0.5f) * kCellSize, 0})) continue;
                const std::array<int, 2> p = at(x + 0.5f, y + 0.5f);
                if (p[0] > 100 && p[0] < 560 && p[1] > 180 && p[1] < 440 && world().free_cell(Deck::kSub, x, y))
                    return p;
            }
        if (!may_look) return {320, 300};
        look_at(9.5f, 16.5f);
        return free_cell(false);
    }

    // The free size plan of tutorial 2: a berth of five by four cells with its corner here.
    static constexpr int kPlanX = 3, kPlanY = 6, kPlanAlong = 5, kPlanAcross = 4;
    static constexpr int kHoldX = 6;  // tutorial 3's hold, at the long hull wall

    void left_cell(int x, int y, float height = kBlueprintHeight) {
        const std::array<int, 2> to = look_at(x + 0.5f, y + 0.5f, height);
        left(to[0], to[1]);
    }

    // A row of the build window, then cells of the plan until one more piece of that kind stands.
    void fit(const std::string& piece) {
        const std::vector<std::string> rows = station.hand.pieces(world());
        const auto row = std::find(rows.begin(), rows.end(), piece);
        check(row != rows.end(), piece + " is offered");
        left(Hand::row(static_cast<int>(row - rows.begin()), static_cast<int>(rows.size()), station.layout().ui_width,
                       station.layout().ui_height));
        const RoomPlacement plan = *station.hand.draft();
        const size_t before = plan.fittings.size();
        // A bunk at the far wall, the door in the near one.
        for (int n = 0; n < plan.along * plan.across; ++n) {
            const int x = plan.x + n % plan.along;
            const int y = piece == "door" ? plan.y + plan.across - 1 - n / plan.along : plan.y + n / plan.along;
            left_cell(x, y);
            if (station.hand.draft()->fittings.size() > before) return;
        }
        check(false, "no place for " + piece);
    }

    // Clicks the floor until the held blueprint lies.
    void lay() {
        for (int y = 300; y < 460; y += 20)
            for (int x = 160; x < 520; x += 30) {
                left(x, y);
                if (station.hand.cursor(world()) == 0x56) return;
            }
        check(false, "the blueprint found no place");
    }

    // Takes the blueprint that lies up again, by a click on its middle.
    void take_up() {
        const RoomPlacement plan = *station.hand.draft();
        const Footprint f = room_footprint(plan);
        const std::array<int, 2> to = at(plan.x + f.along / 2.0f, plan.y + f.across / 2.0f);
        left(to[0], to[1]);
        check(station.hand.cursor(world()) == 0x55, "the blueprint is taken up");
    }

    void trade() {
        const std::vector<Goods>& goods = station.script.trade()->goods;
        for (size_t i = 0; i < goods.size() && i < MissionPanel::kTradeRows; ++i)
            if (goods[i].stock) {
                left(station.panel.trade_item(i));
                return;
            }
        for (size_t i = 0; i < goods.size() && i < MissionPanel::kTradeRows; ++i)
            if (goods[i].bought) {
                left(station.panel.sell_item(i));
                return;
            }
    }

    // The kinds of goods the hold's window lists under basic cargo, its fifth.
    int rows_in_hold() {
        std::set<std::string> kinds;
        for (const Room& room : world().rooms())
            for (const StoredCrate& stored : room.at.cargo) {
                const std::string& type = stored.crate.type;
                if (type != "hard_plan_crate" && type != "furniture_crate" && type != "furniture_plan_crate" &&
                    type != "technology_crate" && type != "scutter_crate")
                    kinds.insert(type + stored.crate.content);
            }
        check(!kinds.empty(), "something is in the hold: " + progress());
        return static_cast<int>(kinds.size());
    }

    // One thing the panel or a message asks for.
    void act() {
        const Message* message = station.script.shown();
        if (message)
            for (const std::string& key : message->keys)
                if (said.find(key + " ") == std::string::npos) said += key + " ";
        const std::optional<RoomPlacement>& draft = station.hand.draft();
        if (tutorial()) {
            const Tutorial t = *tutorial();
            if (seen.find(t.key + " ") == std::string::npos) {
                seen += t.key + " ";
                run(48);  // the camera arrives
                shot(t.key);
            }
            const Rect panel = station.panel.tutorial_window();
            const re::ViewRect v = station.layout().place(panel);
            if (t.wait == Tutorial::Wait::kClick) {
                right(v.x + v.w / 2, v.y + v.h / 2);
                return;
            }
            // Tutorial 4: the buttons of the bio deck's drawer.
            if (const std::optional<Rect> button = station.panel.widget(t.what)) {
                left(*button);
                return;
            }
            if (t.what == "pbuffer_size" && !world().portables.empty()) {
                const PortablePlacement p = world().portables.front();
                const std::array<int, 2> to = at(p.x + 0.5f, p.y + 0.5f, 30);
                left(to[0], to[1]);
                return;
            }
            if (t.what == "pbuffer_test" && !world().buffer.empty()) {
                left(Hand::slot(0, station.layout().ui_width, station.layout().ui_height));
                const std::array<int, 2> to = free_cell();
                left(to[0], to[1]);
                return;
            }
            if (t.what.rfind("findportable ", 0) == 0) {
                const PortablePlacement* p = crate(t.what.substr(13, t.what.find(' ', 13) - 13));
                check(p != nullptr, "nothing to point at: " + t.what);
                const std::array<int, 2> to = at(p->x + 0.5f, p->y + 0.5f, 30);
                right(to[0], to[1]);
                return;
            }
            if (t.what == "opencratebutton") {
                const std::optional<Rect> icon = station.hand.crate_icon(world());
                if (icon) {
                    left(*icon);
                    return;
                }
                // The window was closed: open it again.
                if (const PortablePlacement* p = world().portables.empty() ? nullptr : &world().portables.back()) {
                    const std::array<int, 2> to = at(p->x + 0.5f, p->y + 0.5f, 30);
                    right(to[0], to[1]);
                }
                return;
            }
            const int cursor = station.hand.cursor(world());
            const bool drawn = world().cargo("hard_plan_crate", "berth") > 0;  // tutorial 2 draws its room
            if (t.wait == Tutorial::Wait::kCursor && t.number == 0x57 &&
                cursor == 0) {  // the drawn plan is at the pointer
                left_cell(kPlanX, kPlanY);
                return;
            }
            if (t.wait == Tutorial::Wait::kCursor && t.number == 0x56 && cursor == 0x57) {
                left_cell(kPlanX + kPlanAlong - 1, kPlanY + kPlanAcross - 1);
                return;
            }
            if (t.wait == Tutorial::Wait::kCursor && t.number == 0x56 && cursor == 0x55) {
                if (drawn && draft)
                    left_cell(draft->x + draft->along / 2, draft->y + draft->across / 2);
                else
                    lay();
                return;
            }
            if (t.wait == Tutorial::Wait::kCursor && t.number == 0x58 && cursor == 0x56) {
                left_cell(draft->x, draft->y + draft->across / 2);  // a side
                return;
            }
            if (t.what == "roompanelokbutton" && cursor == 0x58) {
                left_cell(draft->x, draft->y + draft->across / 2);  // set down where it was
                return;
            }
            if (t.wait == Tutorial::Wait::kCursor && t.number == 0x55 && cursor == 0x56) {
                take_up();
                return;
            }
            if (t.what == "roompanelokbutton") {
                // A room that is being furnished for the first time wants its bunk and its door.
                if (draft && !station.hand.tool().empty() && world().count("berth") == 0 && draft->fittings.empty()) {
                    fit("bunk");
                    fit("door");
                }
                const std::optional<Rect> accept = station.hand.accept_button(world());
                check(accept.has_value(), "Accept is there: " + progress());
                left(*accept);
                return;
            }
            if (t.what.rfind("findroom ", 0) == 0) {
                for (const Room& room : world().rooms())
                    if (room.at.type == t.what.substr(9)) {
                        const std::array<int, 2> to =
                            look_at(room.at.x + room.size.along / 2.0f, room.at.y + room.size.across / 2.0f);
                        right(to[0], to[1]);
                        shot("room_window");
                        return;
                    }
            }
            if (t.what == "addfurniturebutton") {
                const std::optional<Rect> edit = station.hand.edit_button(world());
                check(edit.has_value(), "the room's window is up: " + progress());
                left(*edit);
                return;
            }
            if (t.what == "managementoverview") {
                left(station.roster.tab(Roster::Tab::kOverview));
                return;
            }
            if (t.what == "segmentdoor") {
                if (const std::optional<Rect> button = station.hand.door_button()) {
                    const int stored = world().energy.stored, segments = world().segments();
                    left(*button);
                    if (world().segments() > segments)
                        check(world().energy.stored <= stored - world().segment_price(), "the segment is paid");
                    return;
                }
                const std::array<int, 2> to = look_at(world().span(Deck::kSub).end_cell() - 0.5f, 8.5f);
                right(to[0], to[1]);
                shot("bulkhead_button");
                return;
            }
            // Tutorial 3: the hold is drawn up at the hull wall, goods are traded and taken out of it.
            if (t.what == "cargobaybuilt") {
                if (const std::optional<Rect> accept = station.hand.accept_button(world())) {
                    left(*accept);
                    return;
                }
                if (cursor == 0x55) {
                    left_cell(kHoldX + 1, 2);
                    return;
                }
            }
            if (t.what == "pbuffer_size" && world().portables.empty()) {
                if (station.script.trade() && station.script.trade()->open) {
                    const Rect w = station.panel.trade_window();
                    const re::ViewRect on = station.layout().place(w);
                    right(on.x + on.w / 2, on.y + on.h / 2);  // out of the way
                    return;
                }
                if (station.hand.cursor(world()) == 0 && world().buffer.empty()) {
                    const std::array<int, 2> to = look_at(kHoldX + 2.0f, 2.5f);
                    right(to[0], to[1]);
                    shot("hold_window");
                    const Layout& l = station.layout();
                    left(Hand::category_row(4, l.ui_width, l.ui_height));
                    // Below the row that leads back.
                    left(Hand::row(1, 1 + rows_in_hold(), l.ui_width, l.ui_height));
                    return;
                }
            }
            if (t.what.rfind("findpeep ", 0) == 0) {
                for (const Peep& p : world().peeps())
                    if (p.race == t.what.substr(9)) {
                        const std::array<int, 2> to = look_at(p.x + 0.5f, p.y + 0.5f, 40);
                        right(to[0], to[1]);
                        return;
                    }
            }
        }
        if (message && (!tutorial() || tutorial()->wait == Tutorial::Wait::kMessage || message->choice)) {
            left(station.panel.tick_button());
            return;
        }
        // The trader's window: one click a second buys a crate, or sells one back, until the script has counted enough.
        if (!tutorial() && station.script.trade() && station.script.trade()->open) {
            trade();
            run(24);
            return;
        }
        // The bench's blueprint lies and no panel says more: the second click sets it up.
        if (!tutorial() && station.hand.cursor(world()) == 0x56) left(320, 300);
        if (station.script.players() > 1) fight();
        run(24);
    }

    // A right click on the bulkhead towards the higher segments and its first button: break it open, or take what lies
    // behind it.
    void bulkhead() {
        if (!station.hand.door_button()) {
            const std::array<int, 2> to = look_at(world().span(Deck::kSub).end_cell() - 0.5f, 8.5f);
            right(to[0], to[1]);
        }
        const auto buttons = station.hand.door_buttons(world());
        if (!buttons.empty()) left(buttons.front().first);
    }

    // Tutorial 5 where no button is named: agents to shoot, two foes in the management window, then their segments.
    void fight() {
        const std::optional<Tutorial> t = tutorial();
        for (const Peep& p : world().peeps())
            if (!t && p.spy && p.marked[0] < 3) {
                look_at(p.x + 0.5f, p.y + 0.5f, 40);
                const std::array<int, 2> to = at(p.x + 0.5f, p.y + 0.5f, 40);
                left(to[0], to[1]);
                if (station.hand.peep() >= 0) right(to[0], to[1]);  // somebody else stood in front
                return;
            }
        // The panels 91 and 95 stay up until the script goes on; after 96 the second segment needs no panel. Between
        // two panels nothing is done: the next one is on its way.
        const bool war = t ? t->key == "tutorial_tutorial91" || t->key == "tutorial_tutorial95"
                           : seen.find("tutorial_tutorial96 ") != std::string::npos;
        if (!war || world().segments() == 3) return;
        for (int other = 1; other < station.script.players(); ++other)
            if (!station.script.war().at(0, other) && world().segments() == 1) {
                if (!station.roster.is_open()) left(*station.panel.widget("osdpeepmanagement"));
                left(station.roster.tab(Roster::Tab::kOverview));
                left(station.roster.foe(other - 1));
                return;
            }
        if (station.roster.is_open()) left(*station.panel.widget("osdpeepmanagement"));
        if (!world().lock_order() && !world().locks(Deck::kSub, world().span(Deck::kSub).end()).empty()) bulkhead();
    }

    void play() {
        for (int i = 0; i < 2000 && station.script.result() == MissionRun::Result::kRunning; ++i) act();
    }

    std::string progress() {
        std::string rooms;
        for (const Room& room : world().rooms())
            rooms +=
                " " + room.at.type + (room.built() ? "" : " (site)") + " " + std::to_string(room.at.fittings.size());
        return "rooms" + rooms + ", scuzzers " + std::to_string(world().scuzzers().size()) + ", energy " +
               std::to_string(world().energy.stored) + ", round " + std::to_string(world().round()) + ", cursor " +
               std::to_string(station.hand.cursor(world())) + ", waiting for " +
               (tutorial() ? tutorial()->key + " " + tutorial()->what : "nothing") + ", seen " + seen;
    }
};

}  // namespace

RE_TEST_DATA(tutorial_1_is_finished) {
    Play play(game_dir, 30);
    play.play();
    check(play.station.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    check(play.seen.rfind("tutorial_tutorial00 tutorial_tutorial01 ", 0) == 0, play.seen);
    for (const char* key : {"07", "08", "11", "12", "13", "14", "15", "18"})
        check(play.seen.find("tutorial_tutorial" + std::string(key) + " ") != std::string::npos,
              "panel " + std::string(key) + ": " + play.seen);
    // The blueprint is laid, taken up, laid again and accepted; panel 21 is for a player who ran ahead.
    const std::string steps = "tutorial_tutorial18 tutorial_tutorial19 tutorial_tutorial20 tutorial_tutorial22 ";
    check(play.seen.find(steps) != std::string::npos, "the build steps: " + play.seen);
    check(play.seen.find("tutorial_tutorial21 ") == std::string::npos, "never ahead of the script: " + play.seen);
    check(play.said.find("tutorial_tutorial23 ") != std::string::npos, "the closing message: " + play.said);
    check(play.world().count("collector") == 1 && play.world().scutter_count() == 1, "a scuzzer built the collector");
}

RE_TEST_DATA(tutorial_2_is_finished) {
    Play play(game_dir, 31);
    play.play();
    check(play.station.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    // The bench out of its crate, the berth drawn, changed and furnished, the room window, the bulkhead, the grey.
    for (const char* key : {"24", "25", "26", "27", "28", "29", "30", "31", "32", "33",
                            "34", "35", "36", "41", "42", "43", "44", "45", "46", "47"})
        check(play.seen.find("tutorial_tutorial" + std::string(key) + " ") != std::string::npos,
              "panel " + std::string(key) + ": " + play.seen);
    check(play.world().count("plaza_bench") == 1, "the bench stands");
    check(play.world().count("berth") == 1 && play.world().fitted("bunk") >= 1, "the berth has its bunk");
    check(play.world().segments() == 2, "the second segment is open");
}

RE_TEST_DATA(tutorial_3_is_finished) {
    Play play(game_dir, 32);
    play.play();
    check(play.station.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    // The hold's plan out of its crate, built, the trader, the hold's window, a crate out and set down.
    for (const char* key : {"50", "51", "52", "53", "55", "56", "57", "58"})
        check(play.seen.find("tutorial_tutorial" + std::string(key) + " ") != std::string::npos,
              "panel " + std::string(key) + ": " + play.seen);
    check(play.said.find("tutorial_tutorial59 ") != std::string::npos, "the closing call: " + play.said);
    check(play.world().count("cargo_bay") == 1, "the hold stands");
    check(!play.world().portables.empty(), "a crate lies on the deck again");
}

RE_TEST_DATA(tutorial_4_is_finished) {
    Play play(game_dir, 33);
    play.play();
    check(play.station.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    check(play.station.deck == Deck::kBio, "the script leaves only the bio deck");
    // Every panel: land, water, the two further tools, the sizes, the lock.
    for (int key = 70; key <= 79; ++key)
        check(play.seen.find("tutorial_tutorial" + std::to_string(key) + " ") != std::string::npos,
              "panel " + std::to_string(key) + ": " + play.seen);
    check(play.said.find("tutorial_tutorial80 ") != std::string::npos, "the closing message: " + play.said);
    check(!play.station.panel.brush().tool && play.station.panel.brush().size == 3, "locked, the strongest chosen");
}

RE_TEST_DATA(tutorial_5_is_finished) {
    Play play(game_dir, 34);
    play.play();
    check(play.station.script.result() == MissionRun::Result::kWon, "won: " + play.progress());
    // The squad, the agents, the management window, war, the scuzzers at the bulkhead, the captured segment.
    for (int key = 81; key <= 96; ++key)
        check(play.seen.find("tutorial_tutorial" + std::to_string(key) + " ") != std::string::npos,
              "panel " + std::to_string(key) + ": " + play.seen);
    check(play.said.find("tutorial_tutorial97 ") != std::string::npos, "won by the second segment: " + play.said);
    check(play.world().segments() == 3, "both segments are taken");
    check(play.station.script.variable("spiesgenerated") > 6, "the agents came");
}

// Every tutorial's script is understood as far as its commands go.
RE_TEST_DATA(tutorial_scripts_load) {
    for (int mission = 30; mission <= 34; ++mission) MissionRun(game_dir + "/app", mission);
}
