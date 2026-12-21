// The station while it is played: keys and mouse move the camera, 24 ticks a second, and the station runs
// its rounds, 6 a second. Pictures come as fast as the screen takes them; between two ticks the camera is blended.
#pragma once
#include <windows.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include <re/viewport.h>

#include "world/exterior.h"
#include "world/hand.h"
#include "world/station.h"
#include "world/world.h"

namespace startopia {

struct StationPlay {
    // outside: the station from outside instead of the first segment, as the original shows it from the bio deck.
    // language: the folder of text/ the pause menu reads.
    StationPlay(const std::string& game_dir, int mission, bool outside = false,
                const std::string& language = "English");

    // What the camera sees, with the panel over it; seconds since the mission began.
    std::vector<Triangle> view(double seconds, bool opening);

    // The mouse in pixels of the 640x480 picture, and what is done with it. The station from outside takes nothing.
    void point(int x, int y) {
        x_ = x, y_ = y;
        hand.point(x, y);
    }
    void press();
    void cancel();
    void key(char c);

    // Esc: the pause menu opens, and closes again. The mission's clock stands still meanwhile and the station takes
    // nothing but the menu.
    void escape();
    bool paused() const { return paused_ != 0; }
    // What the player chose in the pause menu; take() reads it once.
    enum class Choice { kNone, kRestart, kQuitMission, kQuitGame };
    Choice take() {
        const Choice c = choice_;
        choice_ = Choice::kNone;
        return c;
    }

    // Runs the rounds and ticks that are due. view is where the picture lies in the window. Keys and mouse count only
    // while the window is in front.
    void run(HWND hwnd, const re::ViewRect& view);
    // Time since the mission began, what the animations run on.
    double seconds() const;
    // The opening block has run: the crates stand in the station.
    bool opened() const;

    MissionStart start;
    World world;
    StationScene scene;
    Hand hand;
    std::unique_ptr<Exterior> exterior;
    Camera camera;
    int wheel = 0;  // notches turned since the last tick

private:
    CameraInput read(HWND hwnd, const re::ViewRect& view);
    void draw_pause(std::vector<Triangle>& out);
    const Image& pause_button(int index, bool pointed);
    void redraw();
    static long long counter();

    int drawn_ = 0;  // the world's revision the scene shows

    long long since_ = counter();
    long long paused_ = 0;  // the counter when the pause began, 0: not paused
    long long ticks_ = 0;
    Camera before_;  // the camera one tick ago
    Camera shown_;   // the camera of the last picture
    bool looking_ = false, touched_ = false;
    POINT anchor_ = {};

    int x_ = 0, y_ = 0;  // the pointer, for the pause menu
    Choice choice_ = Choice::kNone;
    Font font_;
    std::string pause_text_[4];  // the buttons of the pause menu, top to bottom
    Image dim_;
    std::map<int, Image> pause_pictures_;  // by index and whether pointed at; a renderer may keep them by address
};

}  // namespace startopia
