// The station while it is played: keys and mouse move the camera, 24 ticks a second, and the station runs
// its rounds, 6 a second. Pictures come as fast as the screen takes them; between two ticks the camera is blended.
#pragma once
#include <windows.h>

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
    StationPlay(const std::string& game_dir, int mission, bool outside = false);

    // What the camera sees, with the panel over it; seconds since the mission began.
    std::vector<Triangle> view(double seconds, bool opening);

    // The mouse in pixels of the 640x480 picture, and what is done with it. The station from outside takes nothing.
    void point(int x, int y) { hand.point(x, y); }
    void press();
    void cancel();
    void key(char c);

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
    void redraw();
    static long long counter();

    int drawn_ = 0;  // the world's revision the scene shows

    long long since_ = counter();
    long long ticks_ = 0;
    Camera before_;  // the camera one tick ago
    Camera shown_;   // the camera of the last picture
    bool looking_ = false, touched_ = false;
    POINT anchor_ = {};
};

}  // namespace startopia
