// Kinds of reports that players sent for one of the rebuilds: a case named report_... per thing that has to hold here.
#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

#include <re/test.h>

#include "options.h"
#include "platform.h"
#include "platform/files.h"

using namespace startopia;
using re::test::check;

namespace {

// A new folder for one case, with the separator.
std::string case_folder(const std::string& name) {
    const std::string dir = temp_folder() + process_id() + "_" + name + "/";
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
