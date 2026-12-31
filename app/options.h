// The command line of startopia.exe. The launcher has a control for every switch; tests/launcher_test.cpp reads
// options.cpp for that.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace startopia {

struct Options {
    // language: a folder of text/, empty: what startopia.ini says, else English.
    std::string game, renderer = "auto", shot, texture, language, profiles;
    bool background = false, quit = false, skip_intro = false, autopilot = false;
    double play_intro = -1;  // seconds of each film shown in any run, 0: all of them, -1: not asked for
    double credits = -1;     // the credits from this second on, -1: not asked for
    // -showcase: the autopilot to watch, in a window at tile (x, y, width, height; width 0: not given).
    bool showcase = false, showcase_sound = false, showcase_hold = false;
    bool showcase_nomusic = false;  // -showcase-nomusic: no music, also none of a film; effects and speech stay
    int tile[4] = {0, 0, 0, 0};
    int speed = 1;       // -showcase-speed: the run so many times as fast, 0: as fast as it can
    std::string record;  // -showcase-record: the video of the run
    int station = 0;     // mission number, 0: none
    bool outside = false, pause = false;
    std::vector<std::pair<std::string, std::string>> settings;  // switches that go before startopia.ini
};

// Whether the command line or STARTOPIA_BACKGROUND asks for a run nobody watches: no message box, no log file. Known
// without parse, whose own errors have to be seen.
bool hidden_run(int argc, const char* const* argv);

// Throws on an unknown argument or a bad value.
Options parse(int argc, const char* const* argv);

// Whether this run may show the performance display: not where pictures are kept or compared (tests, -shot, the
// autopilot and its videos).
bool performance_allowed(const Options& o);

// The given folder, else the key game of the startopia.ini beside the program, else that folder itself (the program
// lies in the original's folder), else the developer layout.
std::string game_folder(const std::string& given, const std::string& beside);

}  // namespace startopia
