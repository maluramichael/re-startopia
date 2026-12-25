#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include <re/test.h>

#include "core/bytes.h"
#include "gfx/bmp.h"
#include "menu/front_end.h"
#include "platform.h"
#include "platform/files.h"
#include "world/sandbox.h"

using namespace startopia;
using re::test::check;

namespace {

// A pixel of the original at 640x480, read from its own screenshots (tools/oracle/scenarios/menu.txt).
struct Point {
    int x, y;
    uint32_t rgb;
    int tolerance;  // per channel
};

void checkpoints(const FrontEnd& front, const char* name, const std::vector<Point>& points) {
    Image image;
    front.draw(image);
    // STARTOPIA_SHOTS=<folder> writes every checked picture, to lay it beside the oracle's (tools/oracle_compare.py).
    if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
        check(write_bmp(std::string(folder) + "/" + name + ".bmp", image), std::string("write ") + name);
    for (const Point& p : points) {
        const uint32_t got = image.at(p.x, p.y);
        bool nearby = true;
        for (int shift = 0; shift < 24; shift += 8)
            nearby = nearby && std::abs(static_cast<int>(got >> shift & 255) -
                                        static_cast<int>(p.rgb >> shift & 255)) <= p.tolerance;
        char text[120];
        std::snprintf(text, sizeof(text), "%s at %d,%d: %06X, original %06X", name, p.x, p.y, got & 0xFFFFFF, p.rgb);
        check(nearby, text);
    }
}

}  // namespace

RE_TEST_DATA(front_end_click_to_mission_1) {
    FrontEnd front(game_dir + "/app", "English", "");
    check(front.screen() == Screen::kProfile, "starts at the profiles");
    front.move(620, 460);
    // Glass, buttons, list, scroll bar, arrows.
    checkpoints(front, "profile",
                {{326, 122, 0x0D0D0F, 6},
                 {200, 250, 0x0E0F16, 6},
                 {230, 135, 0x091D1B, 4},
                 {345, 135, 0x0B1515, 4},
                 {320, 260, 0x0A1E20, 4},
                 {428, 250, 0x338294, 4},
                 {259, 382, 0x08887C, 4},
                 {280, 382, 0x0C2126, 4}});

    front.click(262, 144);
    check(front.screen() == Screen::kNewProfile, "New Profile asks for a name");
    front.type('a');
    front.type('b');
    front.move(620, 460);
    checkpoints(front, "name",
                {{150, 230, 0x0D0D11, 6},
                 {326, 170, 0x0D0D10, 6},
                 {212, 206, 0x091D1C, 4},
                 {208, 203, 0x08897C, 4},
                 {275, 266, 0x091D1E, 6},
                 {360, 266, 0x091D1E, 6},
                 // The avatar's body above the low screen, the nebula below it.
                 {340, 33, 0x3E415F, 12},
                 {506, 366, 0x171127, 12}});
    front.click(357, 265);
    check(front.profiles().size() == 1 && front.profiles()[0] == "ab", "profile created");
    front.move(620, 460);
    // The chosen row and the buttons it opens.
    checkpoints(front, "profile-ab",
                {{217, 172, 0x298F81, 4},
                 {300, 172, 0x22766B, 4},
                 {414, 172, 0x091D1C, 4},
                 {370, 382, 0x0C2126, 4},
                 {346, 145, 0x091D1C, 4}});

    front.click(367, 382);
    check(front.screen() == Screen::kMain && front.profile() == "ab", "main menu with that profile");
    front.move(620, 460);
    // The six buttons, the arrow, the glass and (with room for the lighting) the frame; then the nebula, the antenna,
    // the body to the right and the top left corner of the frame.
    checkpoints(front, "mainmenu",
                {{326, 122, 0x0D0D0F, 6},
                 {326, 385, 0x121320, 6},
                 {230, 145, 0x091D1C, 4},
                 {230, 180, 0x091D1D, 4},
                 {230, 320, 0x0B1F23, 4},
                 {217, 145, 0x08887C, 4},
                 {434, 320, 0x08887C, 4},
                 {259, 382, 0x08887C, 4},
                 {130, 240, 0x0B0A0B, 24},
                 {520, 240, 0x0B0A0E, 24},
                 {119, 201, 0x020202, 12},
                 {440, 25, 0x4F0800, 12},
                 {536, 163, 0x111013, 12},
                 {169, 80, 0x070605, 12}});

    front.click(325, 143);
    check(front.screen() == Screen::kMissions, "Play Missions");
    front.move(620, 460);
    // List, ticked and empty box, the first letter of the list; the body is to the left here.
    checkpoints(front, "missions",
                {{230, 300, 0x0A1F22, 4},
                 {228, 333, 0x03D2B7, 8},
                 {227, 353, 0x000000, 8},
                 {223, 139, 0x091C1B, 4},
                 {228, 141, 0xFFFFFF, 0},
                 {326, 100, 0x0D0C0E, 6},
                 {360, 385, 0x0F1A22, 6},
                 {91, 179, 0x0B0001, 12},
                 {546, 281, 0x111111, 12}});
    check(front.missions().size() == 6, "five tutorials and mission 1");

    front.click(316, 214);
    front.move(620, 460);
    checkpoints(front, "missions-selected",
                {{410, 215, 0x22766B, 4}, {217, 215, 0x0E0E14, 6}, {380, 385, 0x0C2126, 4}, {326, 250, 0x091D1F, 4}});
    check(front.started_mission() == -1, "choosing is not starting");
    front.click(367, 389);
    check(front.started_mission() == 1, "mission 1 started");
}

namespace {

// Plays the animation out in steps of 10 ms; with STARTOPIA_SHOTS every step is written to <folder>/anim, named
// <name>_<milliseconds>.bmp, to lay beside the oracle's pictures. Returns the seconds it took.
double play_out(FrontEnd& front, const char* name) {
    const char* folder = std::getenv("STARTOPIA_SHOTS");
    double t = 0;
    for (; front.animating() && t < 10; t += 0.01) {
        if (folder) {
            Image image;
            front.draw(image);
            char file[200];
            std::snprintf(file, sizeof(file), "%s/anim/%s_%04d.bmp", folder, name,
                          static_cast<int>(std::lround(t * 1000)));
            write_bmp(file, image);
        }
        front.advance(0.01);
    }
    return t;
}

}  // namespace

RE_TEST_DATA(front_end_animation) {
    if (const char* folder = std::getenv("STARTOPIA_SHOTS")) {
        const std::string dir = std::string(folder) + "/anim";
        std::filesystem::create_directories(dir);
    }
    FrontEnd front(game_dir + "/app", "English", "");
    front.move(620, 460);
    front.set_animated(true);
    check(front.animating(), "the opening plays");
    front.click(262, 144);
    check(front.screen() == Screen::kProfile, "nothing reacts while it plays");
    const double opening = play_out(front, "intro");
    check(!front.animating() && opening > 0.5 && opening < 1.2, "the opening ends");
    Image held;
    front.draw(held);

    front.click(262, 144);
    check(front.screen() == Screen::kNewProfile && front.animating(), "a new name is held by the other arm");
    Image first, middle;
    front.draw(first);
    front.advance(0.5);
    front.draw(middle);
    check(first.px != middle.px && middle.px != held.px, "the ship moves");
    check(play_out(front, "name") > 0.5, "the ship takes its time");
    front.type('a');
    front.click(350, 262);
    check(front.screen() == Screen::kProfile && front.animating(), "back to the profiles");
    play_out(front, "back");
    front.click(300, 175);
    front.click(367, 382);
    check(front.screen() == Screen::kMain && front.animating(), "the main menu");
    check(play_out(front, "main") < 0.3, "the same arm only blends the buttons");
    front.click(325, 143);
    check(front.screen() == Screen::kMissions && front.animating(), "missions are held by the left arm");
    check(play_out(front, "missions") > 1.0, "the ship turns");

    Image after;
    front.draw(after);
    front.set_animated(false);
    Image still;
    front.draw(still);
    check(after.px == still.px, "the end of the animation is the still screen");
}

// Only English has all the text files: the menus, the pause menu too, come up in the other languages all the same.
RE_TEST_DATA(front_end_in_another_language) {
    FrontEnd front(game_dir + "/app", "German", "");
    front.pause(true, true);
    Image picture;
    front.draw(picture);
    check(front.text("Interface.Paused") != "Interface.Paused", "the title has a text");
}

// Esc in a mission: the pause menu of the original, clicked through with the mouse of a window.
RE_TEST_DATA(front_end_pause_menu) {
    FrontEnd front(game_dir + "/app", "English", "");
    for (const std::array<int, 2> size : {std::array<int, 2>{640, 480}, {1920, 1080}}) {
        const std::string at = std::to_string(size[0]) + "x" + std::to_string(size[1]) + ": ";
        const Layout l = make_layout(size[0], size[1], 0, true, true);
        // The middle of a spot of the 640x480 design, as a window pixel and back the way the program does it.
        const auto click = [&](int x, int y) {
            const int px = static_cast<int>(std::lround(l.x + x * l.scale));
            const int py = static_cast<int>(std::lround(l.y + y * l.scale));
            front.click(l.scene_x(px), l.scene_y(py));
            return front.take_pause();
        };
        const auto save = [&] { return click(326, 144); };
        const auto load = [&] { return click(326, 179); };
        const auto list_back = [&] { return click(284, 390); };
        const auto options = [&] { return click(326, 214); };
        const auto quit_mission = [&] { return click(326, 249); };
        const auto quit_game = [&] { return click(326, 284); };
        const auto back = [&] { return click(284, 382); };
        const auto yes = [&] { return click(254, 266); };
        const auto no = [&] { return click(387, 266); };

        front.pause(false, false);
        check(front.screen() == Screen::kPause, at + "the pause menu");
        check(save() == PauseChoice::kNone && load() == PauseChoice::kNone && front.screen() == Screen::kPause,
              at + "neither Save nor Load is offered");
        front.offer_saves(true, false);
        check(save() == PauseChoice::kNone && front.screen() == Screen::kSave, at + "Save opens its screen");
        check(list_back() == PauseChoice::kNone && front.screen() == Screen::kPause, at + "back from Save");
        check(load() == PauseChoice::kNone && front.screen() == Screen::kPause, at + "only Save");
        front.offer_saves(true, true);
        check(load() == PauseChoice::kNone && front.screen() == Screen::kLoad, at + "Load opens its screen");
        check(list_back() == PauseChoice::kNone && front.screen() == Screen::kPause, at + "back from Load");

        check(options() == PauseChoice::kNone && front.screen() == Screen::kDisplay, at + "Options");
        check(back() == PauseChoice::kNone && front.screen() == Screen::kPause, at + "back from Options");

        check(quit_mission() == PauseChoice::kNone && front.screen() == Screen::kPauseQuitMission, at + "asks first");
        check(no() == PauseChoice::kNone && front.screen() == Screen::kPause, at + "No");
        quit_mission();
        check(yes() == PauseChoice::kQuitMission, at + "Quit Mission");

        front.pause(true, true);
        quit_game();
        check(front.screen() == Screen::kPauseQuitGame && !front.quit(), at + "Quit StarTopia asks too");
        check(yes() == PauseChoice::kQuitGame, at + "Quit StarTopia");

        front.pause(true, true);
        check(back() == PauseChoice::kResume, at + "Back");
        front.escape();
        check(front.take_pause() == PauseChoice::kResume, at + "Esc");
        quit_mission();
        front.escape();
        check(front.take_pause() == PauseChoice::kNone && front.screen() == Screen::kPause, at + "Esc from a question");
    }
    front.return_to_main();
    check(front.screen() == Screen::kMain && front.started_mission() == -1, "left for the main menu");
    front.click(326, 319);
    check(front.screen() == Screen::kQuit, "the main menu asks as before");

    // Over the two screens: "Paused" comes and goes with the clock. Pixels of the original's pictures.
    front.pause(true, true);
    front.move(620, 460);
    checkpoints(front, "pause",
                {{326, 122, 0x0D0D0F, 6},
                 {230, 145, 0x091D1C, 4},
                 {217, 145, 0x08887C, 4},
                 {434, 285, 0x08887C, 4},
                 {259, 382, 0x08887C, 4},
                 // The stem of the title's P.
                 {235, 14, 0xFFFFFF, 0},
                 {236, 30, 0xFFFFFF, 0}});
    Image lit, dark;
    front.draw(lit);
    front.advance(2.1);
    front.draw(dark);
    check(lit.px != dark.px, "the title blinks");
    front.advance(2.0);
    front.draw(dark);
    check(lit.px == dark.px, "and comes back");
    front.click(326, 249);
    front.move(620, 460);
    checkpoints(front, "quitmission", {{201, 260, 0x08887C, 4}, {334, 260, 0x08887C, 4}});
}

// The screens of the saved games, clicked through like the original's: names, overwrite and delete with their
// questions, more than a list shows.
RE_TEST_DATA(front_end_save_and_load_screens) {
    const std::string list = temp_folder() + "startopia-test-slots.txt", prefix = "save-slots-";
    const auto files = [&] {
        std::vector<std::string> out;
        for (const std::string& file : files_in(temp_folder()))
            if (file.compare(0, prefix.size(), prefix) == 0) out.push_back(temp_folder() + file);
        return out;
    };
    // What an earlier run that failed left.
    for (const std::string& file : files()) std::remove(file.c_str());
    std::remove(list.c_str());

    FrontEnd front(game_dir + "/app", "English", list);
    front.click(262, 144);
    for (const char c : std::string("slots\r")) front.type(c);
    front.click(367, 382);
    check(front.screen() == Screen::kMain && front.keeps_saves(), "a profile keeps saved games");

    const auto click = [&](int x, int y) {
        front.click(x, y);
        return front.take_pause();
    };
    const auto save = [&] { return click(326, 144); };
    const auto load = [&] { return click(326, 179); };
    const auto remove_button = [&] { return click(393, 116); };
    const auto row = [&](int i) { return click(300, 145 + 14 * i); };
    const auto back = [&] { return click(288, 390); };
    const auto forward = [&] { return click(372, 390); };
    const auto yes = [&] { return click(254, 266); };
    const auto no = [&] { return click(387, 266); };
    const auto type = [&](const std::string& name) {
        for (const char c : name) front.type(c);
    };
    const auto rows = [&] {
        const std::vector<FrontEnd::Control> all = front.controls();
        std::vector<std::string> out;
        for (const FrontEnd::Control& c : all)
            if (c.id == FrontEnd::Id::kRow) out.push_back(c.label);
        return out;
    };
    const auto write = [&] { check(write_file(front.chosen_save(), {1}), "written"); };

    front.pause(true, true);
    save();
    front.move(620, 460);
    // Title, Delete, list, the box for the name; the arrow forward is dim while there is no name.
    checkpoints(front, "save-empty",
                {{341, 115, 0x08887C, 4}, {221, 346, 0x08897C, 4}, {300, 333, 0x08897C, 4}, {300, 361, 0x08897C, 4}});
    check(rows().empty() && forward() == PauseChoice::kNone && front.screen() == Screen::kSave, "nothing to save as");
    type("xyzz\b");
    front.move(620, 460);
    checkpoints(front, "save-typed", {{438, 346, 0x08897C, 4}});
    check(front.save_name() == "xyz", "typed, and a letter taken back");
    check(forward() == PauseChoice::kSave && front.chosen_save() == front.slot_file("xyz"), "saved under its name");
    write();

    // One saved game, as in the original's pictures: Load from the pause menu and "Play Saved Game".
    front.pause(true, true);
    load();
    row(0);
    front.move(620, 460);
    checkpoints(front, "load-picked", {{410, 145, 0x22766B, 4}});
    front.return_to_main();
    front.click(326, 214);
    front.move(620, 460);
    checkpoints(front, "load-main", {{230, 300, 0x0A1F22, 4}});
    back();
    check(front.screen() == Screen::kMain, "back to the main menu");

    front.pause(true, true);
    save();
    check(rows() == std::vector<std::string>{"xyz"} && front.save_name().empty(), "it is listed");
    front.move(620, 460);
    checkpoints(front, "save-listed", {{300, 145, 0x091C1B, 6}});
    row(0);
    check(front.save_name() == "xyz", "a row fills the box");
    check(forward() == PauseChoice::kNone && front.screen() == Screen::kOverwriteSave, "asks before writing over");
    front.move(620, 460);
    checkpoints(front, "ask-overwrite", {{201, 260, 0x08887C, 4}, {334, 260, 0x08887C, 4}});
    check(no() == PauseChoice::kNone && front.screen() == Screen::kSave && front.save_name().empty(), "No");
    type("XYZ\r");
    check(front.screen() == Screen::kOverwriteSave, "capitals name the same saved game, Enter saves too");
    check(yes() == PauseChoice::kSave && front.chosen_save() == front.slot_file("xyz"), "Yes writes over it");

    front.pause(true, true);
    save();
    for (const char* bad : {".a", "a.", "a:b", "   ", "what?"}) {
        for (int i = 0; i < 40; ++i) front.type('\b');
        type(std::string(bad) + "\r");
        check(front.screen() == Screen::kSave && front.take_pause() == PauseChoice::kNone,
              std::string("no name: ") + bad);
    }
    for (int i = 0; i < 40; ++i) front.type('\b');
    type(std::string(40, 'a'));
    check(front.save_name().size() == 32, "a name ends somewhere");

    row(0);
    remove_button();
    front.move(620, 460);
    checkpoints(front, "ask-delete", {{201, 260, 0x08887C, 4}});
    check(front.screen() == Screen::kDeleteSave, "Delete asks");
    no();
    check(front.screen() == Screen::kSave && rows().size() == 1, "No keeps it");
    row(0);
    remove_button();
    yes();
    check(front.screen() == Screen::kSave && rows().empty() && files().empty(), "Yes deletes it");

    // Fifteen saved games: a list shows twelve.
    for (int i = 0; i < 15; ++i)
        check(write_file(front.slot_file("game " + std::string(1, static_cast<char>('a' + i))), {1}), "a saved game");
    back();
    load();
    check(front.screen() == Screen::kLoad && rows().size() == 12 && rows().front() == "game a", "by name");
    front.wheel(-2);
    check(rows().front() == "game c", "the wheel turns the list");
    front.wheel(-100);
    check(rows().front() == "game d" && rows().back() == "game o", "up to its end");
    front.wheel(100);
    click(432, 315);
    check(rows().front() == "game d", "its bar too");
    click(432, 140);
    check(rows().front() == "game a", "and back");
    check(forward() == PauseChoice::kNone && front.screen() == Screen::kLoad, "nothing picked yet");
    row(1);
    front.move(620, 460);
    checkpoints(front, "load-many", {{410, 159, 0x22766B, 4}});
    check(forward() == PauseChoice::kLoad && front.chosen_save() == front.slot_file("game b"), "loads the picked one");

    front.pause(true, true);
    load();
    front.escape();
    check(front.screen() == Screen::kPause, "Esc from the list");
    save();
    remove_button();
    front.escape();
    check(front.screen() == Screen::kPause, "Esc from a question");

    // "Play Saved Game" of the main menu shows the same list.
    front.return_to_main();
    front.click(326, 214);
    check(front.screen() == Screen::kLoad && rows().size() == 12, "the same saved games");
    front.click(300, 145);
    front.click(372, 390);
    check(front.started_mission() == 0 && front.from_save() && front.chosen_save() == front.slot_file("game a"),
          "a saved game is started");

    front.return_to_main();
    front.click(326, 319);
    front.move(620, 460);
    checkpoints(front, "quit-main", {{201, 260, 0x08887C, 4}, {334, 260, 0x08887C, 4}});
    front.click(387, 266);
    check(front.screen() == Screen::kMain && !front.quit(), "No");

    // The saved games go with their profile.
    front.click(284, 382);
    front.click(300, 172);
    front.click(388, 144);
    check(front.screen() == Screen::kDeleteProfile, "asks");
    front.move(620, 460);
    checkpoints(front, "ask-profile", {{201, 260, 0x08887C, 4}});
    front.click(254, 266);
    check(front.profiles().empty() && files().empty(), "the profile is deleted with its saved games");
    std::remove(list.c_str());
}

RE_TEST_DATA(front_end_sandbox) {
    FrontEnd front(game_dir + "/app", "English", "");
    front.click(262, 144);
    front.type('a');
    front.type('\r');
    front.click(300, 172);
    front.click(367, 382);
    front.click(325, 179);
    check(front.screen() == Screen::kSandbox, "Sandbox leads to its rules");
    front.move(620, 460);
    // The first box and its ground, a slider's bar and mark, the arrow of a list.
    checkpoints(front, "sandbox",
                {{335, 48, 0x08897C, 4},
                 {440, 48, 0x08897C, 4},
                 {337, 48, 0x071B18, 4},
                 {449, 69, 0x08897C, 4},
                 {554, 69, 0x08897C, 4},
                 {502, 60, 0x08897C, 4},
                 {502, 78, 0x08897C, 4},
                 {430, 174, 0x08897C, 4}});
    const auto row_y = [](int row) { return 48 + 21 * row; };
    front.click(388, row_y(kRowWinEnergy));
    front.click(545, row_y(kRowWinEnergy));
    check(front.rules().on[kRowWinEnergy] && front.rules().value(kRowWinEnergy) == 950000,
          "switched on and set, as in the original");
    front.click(455, row_y(kRowWinEnergy));
    check(front.rules().value(kRowWinEnergy) == 250000, "further left");
    front.click(388, row_y(kRowEnergy));
    front.move(620, 460);
    checkpoints(front, "sandbox-list", {{337, 230, 0x023D35, 4}, {335, 230, 0x08897C, 4}});
    front.click(388, row_y(kRowEnergy) + 16 + 14 * 2);  // the third entry of the list below the box
    check(front.rules().choice[kRowEnergy] == 2, "picked from the list");
    front.click(388, row_y(kRowEnergy));
    front.click(620, 460);
    front.click(388, row_y(kRowSpies));
    check(front.rules().choice[kRowEnergy] == 2 && front.screen() == Screen::kSandbox, "a click beside closes it");
    front.click(620, 460);
    front.click(388, row_y(kRowWar));
    check(!front.rules().on[kRowWar], "war switched off");
    front.click(388, row_y(kRowAis));
    front.click(388, row_y(kRowAis) + 16 + 14 * 1);  // the second entry of the list
    check(front.rules().choice[kRowAis] == 1, "one computer player");
    front.click(288, 427);
    check(front.screen() == Screen::kMain, "back to the main menu");
    front.click(325, 179);
    front.click(371, 427);
    check(front.started_mission() == kSandboxMission && front.rules().choice[kRowEnergy] == 2, "the game starts");
}
