// Kinds of reports that players sent for one of the rebuilds: a case named report_... per thing that has to hold here.
#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

#include <re/test.h>

#include "options.h"
#include "platform.h"
#include "platform/files.h"
#include "re/launcher/system.h"
#include "start_log.h"

using namespace startopia;
using re::test::check;

namespace {

// A new folder for one case, with the separator. New at each call: the leak check runs a case twice.
std::string case_folder(const std::string& name) {
    static int count = 0;
    const std::string dir = temp_folder() + process_id() + "_" + name + std::to_string(++count) + "/";
    make_folder(dir);
    return dir;
}

}  // namespace

RE_TEST(report_portable_data_switch) {
    for (const char* name : {"-data", "-game"}) {
        const char* const argv[] = {"startopia", name, "somewhere"};
        check(parse(3, argv).game == "somewhere", name);
    }
}

RE_TEST(report_portable_ini_names_the_game) {
    const std::string dir = case_folder("ini");
    std::ofstream(dir + "startopia.ini") << "language=German\ngame=E:\\StarTopia\n";
    make_folder(dir + "data");
    check(game_folder("", dir) == "E:\\StarTopia", "the key game of the ini beside the program");
    check(game_folder("elsewhere", dir) == "elsewhere", "the switch goes before it");
}

RE_TEST(report_portable_found_inside_the_original) {
    const std::string dir = case_folder("inside");
    make_folder(dir + "data");
    check(game_folder("", dir) == dir, "data beside the program");
}

RE_TEST(report_portable_saves_beside_the_program) {
    const std::string dir = case_folder("saves");
    const std::string without = user_folder(dir);
    check(without == user_folder() && without.find("re-startopia") != std::string::npos,
          "the player's folder without a folder user: " + without);
    make_folder(dir + "user");
    const std::string with = user_folder(dir);
    check(with.rfind(dir + "user", 0) == 0 && with.size() == dir.size() + 5 && path_exists(with),
          "the folder user beside the program: " + with);
}

RE_TEST(report_start_failure_log) {
    const std::string dir = case_folder("copy");
    check(log_head(dir).find("\nedition: no GOG files (disc or Steam), languages: none") != std::string::npos,
          "an empty folder: " + log_head(dir));
    make_folder(dir + "text");
    make_folder(dir + "text/German");
    std::ofstream(dir + "text/German/FrontEnd.txt") << "x";
    std::ofstream(dir + "goggame.dll") << "x";
    const std::string head = log_head(dir);
    check(head.rfind("RE Startopia ", 0) == 0 && head.find("\nsystem: ") != std::string::npos &&
              head.find("\ngame folder: " + dir) != std::string::npos &&
              head.find("\nedition: GOG, languages: German") != std::string::npos,
          head);

    // The game itself, hidden, on a folder without the game.
    const std::string empty = case_folder("empty"), log = case_folder("log") + "startopia.log";
    re::launcher::Run start;
    start.exe = STARTOPIA_APP;
    start.args = {"-data", empty, "-background"};
    start.wait = true;
    start.timeout_ms = 6 * 60 * 1000;  // as generous as for the other runs of the engine
    re::launcher::set_env("STARTOPIA_LOG", log);
    const re::launcher::RunResult result = re::launcher::run(start);
    re::launcher::set_env("STARTOPIA_LOG", "");
    check(result.started && !result.timed_out && result.exit_code == 1,
          "exit code " + std::to_string(result.exit_code));

    std::vector<std::string> lines;
    std::ifstream in(log);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    check(!lines.empty() && lines.front().rfind("RE Startopia ", 0) == 0, "the head comes first");
    check(std::find(lines.begin(), lines.end(), "game folder: " + empty) != lines.end(), "the folder is named");
    check(lines.size() >= 2 && lines[lines.size() - 2] == "start: pictures" &&
              lines.back().rfind("error: cannot open " + empty, 0) == 0 &&
              lines.back().find("backdrop") != std::string::npos,
          "the last lines name the step and the missing file: " + (lines.empty() ? "no log" : lines.back()));
}
