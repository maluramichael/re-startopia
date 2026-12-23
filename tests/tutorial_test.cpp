// The tutorials played to their end with what a player has: the pointer and both buttons on the station as the window
// gets them. With STARTOPIA_SHOTS each new panel leaves a picture.
#include <cstdlib>
#include <optional>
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

    // A free cell in the picture, away from the panels at the edges.
    std::array<int, 2> free_cell() {
        for (int y = 12; y < 26; ++y)
            for (int x = 6; x < 14; ++x) {
                const std::array<int, 2> p = at(x + 0.5f, y + 0.5f);
                if (p[0] > 100 && p[0] < 560 && p[1] > 180 && p[1] < 440 && world().free_cell(Deck::kSub, x, y))
                    return p;
            }
        return {320, 300};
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

    // One thing the panel or a message asks for.
    void act() {
        const Message* message = station.script.shown();
        if (message)
            for (const std::string& key : message->keys)
                if (said.find(key + " ") == std::string::npos) said += key + " ";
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
            if (t.wait == Tutorial::Wait::kCursor && t.number == 0x56 && cursor == 0x55) {
                lay();
                return;
            }
            if (t.wait == Tutorial::Wait::kCursor && t.number == 0x55 && cursor == 0x56) {
                take_up();
                return;
            }
            if (t.what == "roompanelokbutton") {
                const std::optional<Rect> accept = station.hand.accept_button(world());
                check(accept.has_value(), "Accept is there: " + progress());
                left(*accept);
                return;
            }
        }
        if (message && (!tutorial() || tutorial()->wait == Tutorial::Wait::kMessage || message->choice)) {
            left(station.panel.tick_button());
            return;
        }
        run(24);
    }

    void play() {
        for (int i = 0; i < 2000 && station.script.result() == MissionRun::Result::kRunning; ++i) act();
    }

    std::string progress() {
        return "round " + std::to_string(world().round()) + ", cursor " + std::to_string(station.hand.cursor(world())) +
               ", waiting for " + (tutorial() ? tutorial()->key + " " + tutorial()->what : "nothing") + ", seen " +
               seen;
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

// Every tutorial's script is understood as far as its commands go; tutorial 5 waits for combat.
RE_TEST_DATA(tutorial_scripts_load) {
    for (int mission = 30; mission <= 33; ++mission) MissionRun(game_dir + "/app", mission);
}
