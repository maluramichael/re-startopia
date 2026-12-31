// The Gyro and the Fighting Pit are in the original's files, but no player ever gets one (docs/mechanik.md). These
// cases hold the half of the proof that lies in the data.
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <set>
#include <sstream>
#include <string>

#include <re/test.h>

#include "core/bytes.h"
#include "world/class_data.h"
#include "world/mission.h"
#include "world/script.h"

using namespace startopia;
using re::test::check;

namespace {

const std::set<std::string> kUnused{"fighting_pit", "gyro"};

std::string text_of(const std::filesystem::path& path) {
    const Bytes bytes = read_file(path.string());
    return lower(std::string(bytes.begin(), bytes.end()));
}

struct Missions {
    std::map<std::string, std::string> scripts, lists;  // path to text, in lower case
};

Missions missions_of(const std::string& game_dir) {
    Missions found;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(game_dir + "/app/missions")) {
        const std::string kind = lower(entry.path().extension().string());
        if (kind == ".txt") found.scripts[entry.path().string()] = text_of(entry.path());
        if (kind == ".csv") found.lists[entry.path().string()] = text_of(entry.path());
    }
    return found;
}

// The names of the lists that "trader" commands call.
std::set<std::string> called_lists(const std::string& script) {
    std::set<std::string> names;
    std::istringstream lines(script);
    for (std::string line, command, name; std::getline(lines, line);) {
        std::istringstream words(line);
        if (words >> command >> name && command == "trader" && name.size() > 2)
            names.insert(name.substr(1, name.size() - 2));
    }
    return names;
}

// Whether a list has a share in its stock, or one that is always there, for a plan or the technology of these rooms.
bool sells_unused(const std::string& list) {
    std::istringstream lines(list);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream columns(line);
        std::string type, room, share, wanted, adjust, essential;
        std::getline(columns, type, ',');
        std::getline(columns, room, ',');
        std::getline(columns, share, ',');
        std::getline(columns, wanted, ',');
        std::getline(columns, adjust, ',');
        std::getline(columns, essential, ',');
        if ((type == "hard_plan_crate" || type == "technology_crate") && kUnused.count(script_word(room)) &&
            (std::atoi(share.c_str()) > 0 || std::atoi(essential.c_str()) > 0))
            return true;
    }
    return false;
}

}  // namespace

RE_TEST_DATA(no_trader_that_comes_sells_a_gyro_or_a_fighting_pit) {
    const Missions missions = missions_of(game_dir);
    std::set<std::string> called;
    for (const auto& [path, script] : missions.scripts) called.merge(called_lists(script));
    check(called.count("arona0001.csv") && called.count("grey0001a.csv"), "the lists of the sandbox are called");
    std::set<std::string> sellers;
    for (const auto& [path, list] : missions.lists)
        if (sells_unused(list)) sellers.insert(lower(std::filesystem::path(path).filename().string()));
    // Left-overs of the makers.
    check(sellers == std::set<std::string>{"arona0002.csv", "trader0000.csv", "trader0001.csv", "trader0002.csv"},
          "the lists that would sell one");
    for (const std::string& name : sellers) check(!called.count(name), name + " is called by no script");
}

RE_TEST_DATA(no_mission_lets_a_gyro_or_a_fighting_pit_be_researched) {
    int folders = 0;
    for (const auto& entry : std::filesystem::directory_iterator(game_dir + "/app/missions")) {
        const std::string name = entry.path().filename().string();
        if (!entry.is_directory() ||
            !std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::isdigit(c); }))
            continue;
        ++folders;
        const ClassData data = load_class_data(game_dir + "/app", std::stoi(name));
        for (const std::string& room : kUnused) {
            const auto tech = data.tech.find(room);
            check(tech != data.tech.end() && !tech->second.second, room + " cannot be researched in " + name);
        }
    }
    check(folders > 10, "the folders of the missions");
}

RE_TEST_DATA(no_script_gives_or_sets_down_a_gyro_or_a_fighting_pit) {
    std::string found;
    for (const auto& [path, script] : missions_of(game_dir).scripts) {
        std::istringstream lines(script);
        for (std::string line, command; std::getline(lines, line);) {
            std::istringstream words(line);
            if (!(words >> command)) continue;
            const bool gives = command == "discover" || command == "place_room" || command == "placeroom" ||
                               command == "placeportable";
            const bool unused = std::any_of(kUnused.begin(), kUnused.end(), [&](const std::string& room) {
                return line.find(room) != std::string::npos;
            });
            if (gives && unused) found += " " + path + ": " + line;
        }
    }
    check(found.empty(), "a script gives one:" + found);
    for (const std::string& room : kUnused) check(!room_known(room), "the engine has no " + room);
}
