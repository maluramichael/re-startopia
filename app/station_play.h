// The station while it is played: keys and mouse move the camera, 24 ticks a second.
#pragma once
#include <windows.h>

#include <string>

#include <re/viewport.h>

#include "world/station.h"

namespace startopia {

struct StationPlay {
    StationPlay(const std::string& game_dir, int mission);

    // Runs the ticks that are due; true if there were any, the models move then. view is where the picture lies in the
    // window. Keys and mouse count only while the window is in front.
    bool run(HWND hwnd, const re::ViewRect& view);
    // Time since the mission began, what the animations run on.
    double seconds() const { return (GetTickCount() - since_) / 1000.0; }
    // The opening block has run: the crates stand in the station.
    bool opened() const;

    MissionStart start;
    StationScene scene;
    Camera camera;
    int wheel = 0;  // notches turned since the last tick

private:
    CameraInput read(HWND hwnd, const re::ViewRect& view);

    DWORD since_ = GetTickCount();
    long long ticks_ = 0;
    bool looking_ = false, touched_ = false;
    POINT anchor_ = {};
};

}  // namespace startopia
