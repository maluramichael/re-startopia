#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"
#include "menu/front_end.h"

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
        bool near = true;
        for (int shift = 0; shift < 24; shift += 8)
            near = near && std::abs(static_cast<int>(got >> shift & 255) - static_cast<int>(p.rgb >> shift & 255)) <=
                               p.tolerance;
        char text[120];
        std::snprintf(text, sizeof(text), "%s at %d,%d: %06X, original %06X", name, p.x, p.y, got & 0xFFFFFF, p.rgb);
        check(near, text);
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
