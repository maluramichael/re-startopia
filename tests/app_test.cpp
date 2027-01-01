#ifdef _WIN32
#include <windows.h>
#else
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <string>

#include <re/test.h>
#include <re/viewport.h>

#include "autopilot.h"
#include "core/bytes.h"
#include "formats/dds.h"
#include "gfx/bmp.h"
#include "gfx/renderer.h"
#include "menu/credits.h"
#include "menu/opening.h"
#include "platform.h"

using namespace startopia;
using re::test::check;

namespace {
// What a failed run printed: the level seed it names at the start and its last lines.
void print_end(const std::string& output) {
    std::ifstream in(output);
    std::string seed;
    std::deque<std::string> last;
    for (std::string line; std::getline(in, line);) {
        if (line.find("level seed") != std::string::npos) seed = line;
        last.push_back(line);
        if (last.size() > 20) last.pop_front();
    }
    if (!seed.empty()) std::printf("  %s\n", seed.c_str());
    for (const std::string& line : last) std::printf("  %s\n", line.c_str());
}

// Runs the program with these arguments and says whether it exited with 0. The limit is generous on purpose:
// check.py runs at BelowNormal priority, and on a loaded machine starting an exe has taken over 80 s. Under
// AddressSanitizer a mission takes several times as long; that limit stays under the 30 min of the test frame.
bool run_program(const std::string& program, const std::string& arguments,
                 [[maybe_unused]] int at_most) {  // minutes, Windows only
    std::string command = "\"" + program + "\" " + arguments;
#ifdef _WIN32
    // What the game prints goes to a file of this test process, to be shown when the run fails.
    const std::string output = temp_folder() + "startopia-run-" + std::to_string(GetCurrentProcessId()) + ".txt";
    SECURITY_ATTRIBUTES inherited = {sizeof(inherited), nullptr, TRUE};
    const HANDLE file = CreateFileA(output.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherited, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    STARTUPINFOA startup = {sizeof(startup)};
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = startup.hStdError = file;
    PROCESS_INFORMATION process = {};
    const auto start = std::chrono::steady_clock::now();
    const BOOL started =
        CreateProcessA(nullptr, &command[0], nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &process);
    CloseHandle(file);
    if (!started) return false;
#ifdef __SANITIZE_ADDRESS__
    const DWORD minutes = std::min(5 * at_most, 29);
#else
    const DWORD minutes = at_most;
#endif
    const bool finished = WaitForSingleObject(process.hProcess, minutes * 60 * 1000) == WAIT_OBJECT_0;
    if (!finished) {
        TerminateProcess(process.hProcess, 1);
        WaitForSingleObject(process.hProcess, 5000);  // terminating is asynchronous
    }
    DWORD code = STILL_ACTIVE;
    GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start;
    std::printf("startopia: exit code %lu after %.1f s%s\n", code, seconds.count(), finished ? "" : " (timed out)");
    const bool won = finished && code == 0;
#else
    const std::string output = temp_folder() + "startopia-run-" + std::to_string(getpid()) + ".txt";
    command += " >\"" + output + "\" 2>&1";
    std::fflush(stdout);
    const int status = std::system(command.c_str());  // the watchdog of the test frame ends a run that hangs
    std::printf("startopia: exit code %d\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
    const bool won = WIFEXITED(status) && WEXITSTATUS(status) == 0;
#endif
    if (!won) print_end(output);
    std::remove(output.c_str());
    return won;
}

bool run_app(const std::string& arguments, int at_most = 5) {
    return run_program(STARTOPIA_APP, arguments, at_most);
}

}  // namespace

// -shot of the program itself: one texture of the game, drawn invisibly, equal to the software picture.
RE_TEST_DATA(app_shot) {
    const std::string texture = "data/Screens/backdrop texture.tga.ddt";
    const std::string temp = temp_folder(), shot = temp + "shot.bmp", expected = temp + "expected.bmp";
    std::remove(shot.c_str());

    check(run_app("-game \"" + game_dir + "/app\" -shot \"" + shot + "\" \"" + texture + "\""),
          "startopia -shot exits with 0");

    const Image source = decode_dds(read_file(game_dir + "/app/" + texture));
    Image frame(1024, 768);
    blit_nearest(source, re::fit_view(source.w, source.h, frame.w, frame.h, true), frame);
    check(write_bmp(expected, frame) && read_file(shot) == read_file(expected), "the shot shows the texture");
}

// The real start: two seconds of each film, then the menu. With -playintro the program fails if a film's sound does not
// reach the sound output.
RE_TEST_DATA(app_plays_the_films) {
    const std::string temp = temp_folder(), plain = temp + "menu.bmp", after = temp + "menu-after-films.bmp";
    std::remove(plain.c_str());
    std::remove(after.c_str());
    const std::string base = "-game \"" + game_dir + "/app\" -shot ";
    check(run_app(base + "\"" + plain + "\""), "menu shot");
    const auto start = std::chrono::steady_clock::now();
    check(run_app(base + "\"" + after + "\" -playintro 2"), "films with sound, then the menu");
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start;
    check(seconds.count() >= 4, "both films were shown");
    const Bytes a = read_file(plain), b = read_file(after);
    check(!a.empty() && a == b, "the menu comes after them");
}

// startopia.ini lies beside the program, and skip_intro=0 there plays the films also in hidden runs. Cases that run at
// the same time (tools/test_select.py --jobs) share the built program, so this case writes it beside a link of its own.
RE_TEST_DATA(app_skips_films_by_default) {
    namespace fs = std::filesystem;
    const fs::path folder = fs::path(temp_folder()) / ("startopia-films-" + process_id());
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    fs::create_directories(folder, ignored);
    const fs::path program = folder / fs::path(STARTOPIA_APP).filename();
    std::error_code linked;
    fs::create_hard_link(STARTOPIA_APP, program, linked);
    check(!linked || fs::copy_file(STARTOPIA_APP, program, ignored), "a program of its own");
    const std::string app = program.string(), settings = (folder / "startopia.ini").string();
    const std::string temp = temp_folder(), plain = temp + "menu-default.bmp", after = temp + "menu-with-films.bmp";
    std::remove(plain.c_str());
    std::remove(after.c_str());
    const std::string base = "-game \"" + game_dir + "/app\" -shot ";
    check(run_program(app, "-game \"" + game_dir + "/app\" -background -shot \"" + plain + "\"", 5),
          "hidden run without setting keeps films skipped");
    std::ofstream(settings) << "skip_intro=0\n";
    const auto start = std::chrono::steady_clock::now();
    check(run_program(app, base + "\"" + after + "\" -playintro 2", 5), "explicit playintro still plays films");
    const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start;
    check(seconds.count() >= 4, "explicit playintro shows both films");
    fs::remove_all(folder, ignored);
    check(!read_file(plain).empty() && read_file(plain) == read_file(after), "the menu picture is unchanged");
}

// The credits in the program: a picture from their middle, and their last seconds in real time until it closes itself.
RE_TEST_DATA(app_rolls_the_credits) {
    const std::string shot = temp_folder() + "credits.bmp", app = game_dir + "/app";
    std::remove(shot.c_str());
    const int opening = static_cast<int>(CreditsOpening(app).length()) + 1;
    // Arona's speech, then the text.
    for (const int at : {40, opening + 65}) {
        std::remove(shot.c_str());
        check(run_app("-game \"" + app + "\" -credits " + std::to_string(at) + " -shot \"" + shot + "\""), "shot");
        check(!read_file(shot).empty(), "a picture at " + std::to_string(at));
    }
    const int late = opening + static_cast<int>(Credits(app, "English").length()) - 3;
    check(run_app("-game \"" + app + "\" -credits " + std::to_string(late) + " -background"), "they end by themselves");
}

// Messages keep the other watchdog quiet, so a placement is timed by itself.
RE_TEST(autopilot_times_one_placement) {
    Attempt attempt;
    const RoomPlacement berth{"berth", 3, 24}, vendor{"vendor", 3, 24};
    check(attempt.rounds(berth, 100) == 0 && attempt.rounds(berth, 700) == 600, "the same placement adds up");
    check(attempt.rounds(vendor, 800) == 0 && attempt.rounds(berth, 900) == 0, "another one starts anew");
}

// The cases that play a whole mission are left out of the leak check: it measures its own process, not the game it
// starts, and the debug build takes a quarter of an hour for one mission.
#ifndef _DEBUG
// The autopilot plays from the first menu to the win screen of mission 1. It only sees the game as const, so all it
// can do is what a player does: pointer, buttons, typed characters and camera keys.
RE_TEST_DATA(autopilot_wins_mission_1) {
    check(run_app("-game \"" + game_dir + "/app\" -autopilot -background"), "mission 1 is won");
}

RE_TEST_DATA(autopilot_wins_mission_2) {
    check(run_app("-game \"" + game_dir + "/app\" -station 2 -autopilot -background"), "mission 2 is won");
}

RE_TEST_DATA(autopilot_wins_mission_3) {
    check(run_app("-game \"" + game_dir + "/app\" -station 3 -autopilot -background"), "mission 3 is won");
}

// Its folder is 11.
RE_TEST_DATA(autopilot_wins_mission_4) {
    check(run_app("-game \"" + game_dir + "/app\" -station 11 -autopilot -background"), "mission 4 is won");
}

// Its folder is 12.
RE_TEST_DATA(autopilot_wins_mission_5) {
    check(run_app("-game \"" + game_dir + "/app\" -station 12 -autopilot -background"), "mission 5 is won");
}

// Its folder is 05. The delivery is due after a fixed time, so the run takes longer than the others.
RE_TEST_DATA(autopilot_wins_mission_6) {
    check(run_app("-game \"" + game_dir + "/app\" -station 5 -autopilot -background", 15), "mission 6 is won");
}

// Its folder is 06.
RE_TEST_DATA(autopilot_wins_mission_7) {
    check(run_app("-game \"" + game_dir + "/app\" -station 6 -autopilot -background", 15), "mission 7 is won");
}

// Its folder is 07. A race against the opponent for the ritual.
RE_TEST_DATA(autopilot_wins_mission_8) {
    check(run_app("-game \"" + game_dir + "/app\" -station 7 -autopilot -background", 15), "mission 8 is won");
}

// Its folder is 08. Three opponents that overreach and cannot pay their rent.
RE_TEST_DATA(autopilot_wins_mission_9) {
    check(run_app("-game \"" + game_dir + "/app\" -station 8 -autopilot -background", 15), "mission 9 is won");
}

// Its folder is 09. Three allied opponents: it takes their segments, then buys what is left until all 48 decks are its
// own.
RE_TEST_DATA(autopilot_wins_mission_10) {
    check(run_app("-game \"" + game_dir + "/app\" -station 9 -autopilot -background", 29), "mission 10 is won");
}

// -showcase is the same run in a tile; here hidden, which skips no step of it. -shot keeps its last picture.
RE_TEST_DATA(app_showcase_runs_to_the_end) {
    const std::string shot = temp_folder() + "showcase.bmp";
    std::remove(shot.c_str());
    check(run_app("-game \"" + game_dir +
                  "/app\" -showcase -showcase-speed max -showcase-window 0,0,960,570 "
                  "-background -shot \"" +
                  shot + "\""),
          "mission 1 is won in a tile");
    check(!read_file(shot).empty(), "its last picture");
    check(!run_app("-game \"" + game_dir + "/app\" -showcase -showcase-speed 0 -background"), "no speed of 0");
}

// The video of a run at 128x, so only some hundred pictures are encoded. Needs ffmpeg in PATH.
RE_TEST_DATA(app_records_the_autopilot) {
#ifdef _WIN32
    if (std::system("ffmpeg -version >nul 2>&1") != 0) {
        std::printf("no ffmpeg, the recording is not tested\n");
        return;
    }
    const std::string video = temp_folder() + "run.mp4";
    std::remove(video.c_str());
    check(run_app("-game \"" + game_dir + "/app\" -showcase-record \"" + video +
                  "\" -showcase-nomusic -showcase-speed 128"),
          "mission 1 is filmed to its end");
    check(read_file(video).size() > 100000, "a video");
#endif
}

#endif

// Esc in a mission opens the pause menu (-pause starts with it open): the picture shows it over the station.
RE_TEST_DATA(app_pause_menu) {
    const std::string temp = temp_folder(), running = temp + "station.bmp", paused = temp + "station-pause.bmp";
    std::remove(running.c_str());
    std::remove(paused.c_str());
    const std::string base = "-game \"" + game_dir + "/app\" -station 1 -shot ";
    check(run_app(base + "\"" + running + "\""), "station shot");
    check(run_app(base + "\"" + paused + "\" -pause"), "pause shot");
    const Bytes a = read_file(running), b = read_file(paused);
    check(!a.empty() && a.size() == b.size() && a != b, "the pause menu changes the picture");
}
