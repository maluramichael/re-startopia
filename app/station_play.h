// The station while it is played: keys and mouse move the camera, 24 ticks a second.
#pragma once
#include <windows.h>

#include <string>

#include <re/viewport.h>

#include "world/station.h"

namespace startopia {

struct StationPlay {
    StationPlay(const std::string& game_dir, int mission);

    // Runs the ticks that are due; true if the camera moved. view is where the picture lies in the window. Keys and
    // mouse count only while the window is in front.
    bool run(HWND hwnd, const re::ViewRect& view);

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
