#include <re/ci_path.h>

#include "world/class_data.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "formats/text.h"
#include "world/mission.h"

namespace startopia {
std::string script_word(std::string s) {
    for (char& c : s) c = c == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

namespace {

void read_classes(ClassData& data, const std::string& path) {
    for (const TextLine& line : parse_text(read_file(path))) {
        const size_t blank = line.section.find(' ');
        if (blank == std::string::npos || line.key.empty()) continue;
        const std::string kind = script_word(line.section.substr(0, blank));
        if (kind != "room" && kind != "peep" && kind != "furn" && kind != "disease") continue;
        ClassValues& values = data.classes[kind + " " + script_word(line.section.substr(blank + 1))];
        int* field = line.key == "CostToBuild"               ? &values.cost_to_build
                     : line.key == "RunningCostPerMapSquare" ? &values.running_cost_per_square
                     : line.key == "CostToAddDoor"           ? &values.cost_to_add_door
                     : line.key == "RecycleValue"            ? &values.recycle_value
                     : line.key == "CostToBuyFurniture"      ? &values.cost_to_buy_furniture
                     : line.key == "VerminRatio"             ? &values.vermin_ratio
                     : line.key == "Contagion"               ? &values.contagion
                                                             : nullptr;
        if (field) *field = std::stoi(line.value);
    }
}

// "SHOP_MUSIC,1000,1": what it takes to find it out, and whether that can be done at all.
void read_tech(ClassData& data, const std::string& path) {
    std::ifstream in(re::ci_path(path));
    for (std::string line; std::getline(in, line);) {
        std::istringstream columns(line);
        std::string name, points, open;
        if (!std::getline(columns, name, ',') || !std::getline(columns, points, ',') ||
            !std::getline(columns, open, ','))
            continue;
        if (points.empty() || !std::isdigit(static_cast<unsigned char>(points[0]))) continue;
        data.tech[script_word(name)] = {std::stoi(points), std::atoi(open.c_str()) != 0};
    }
}

// Columns: the name, mostly a description, the value.
void read_tuning(ClassData& data, const std::string& path) {
    for (const TextLine& line : parse_text(read_file(path))) {
        const std::string text = line.key.empty() ? line.value : line.key + " " + line.value;
        const size_t name_end = text.find_first_of(" \t"), value = text.find_last_of(" \t");
        if (name_end != std::string::npos) data.tuning[text.substr(0, name_end)] = text.substr(value + 1);
    }
}

// Blocks "NAME: description" of rows "numbers (kind of peep)"; a "TESTS:" line between them says nothing new.
void read_moods(ClassData& data, const std::string& path) {
    std::ifstream in(re::ci_path(path));
    std::string block;
    for (std::string line; std::getline(in, line);) {
        const size_t colon = line.find(':');
        if (line.rfind("MOOD_", 0) == 0 || line.rfind("CUTOFF_", 0) == 0 || line.rfind("POOREST", 0) == 0 ||
            line.rfind("RICHEST", 0) == 0) {
            block = line.substr(0, colon);
            continue;
        }
        const size_t open = line.find('('), close = line.find(')');
        if (block.empty() || open == std::string::npos || close == std::string::npos || close < open) continue;
        std::istringstream numbers(line.substr(0, open));
        std::vector<int> values;
        for (int v = 0; numbers >> v;) values.push_back(v);
        if (values.empty()) continue;
        // The moods files call two races otherwise than the scripts do.
        std::string peep = script_word(line.substr(open + 1, close - open - 1));
        if (peep == "zedem") peep = "zedem_monk";
        if (peep == "scientist") peep = "turakken";
        data.moods[block][peep] = values;
    }
}

}  // namespace

const ClassValues& ClassData::room(const std::string& type) const {
    const auto found = classes.find("room " + type);
    if (found == classes.end()) throw std::runtime_error("no class data for room " + type);
    return found->second;
}

const ClassValues& ClassData::furniture(const std::string& type) const {
    const auto found = classes.find("furn " + type);
    if (found == classes.end()) throw std::runtime_error("no class data for furniture " + type);
    return found->second;
}

const std::vector<int>& ClassData::mood(const std::string& block, const std::string& peep) const {
    const auto found = moods.find(block);
    if (found != moods.end()) {
        const auto row = found->second.find(peep);
        if (row != found->second.end()) return row->second;
    }
    throw std::runtime_error("no mood values " + block + " for " + peep);
}

int ClassData::number(const std::string& tuning_name) const {
    const auto found = tuning.find(tuning_name);
    if (found == tuning.end()) throw std::runtime_error("no tuning value " + tuning_name);
    return std::stoi(found->second);
}

double ClassData::real(const std::string& tuning_name) const {
    const auto found = tuning.find(tuning_name);
    if (found == tuning.end()) throw std::runtime_error("no tuning value " + tuning_name);
    return std::stod(found->second);
}

ClassData load_class_data(const std::string& game_dir, int mission,
                          const std::vector<std::pair<std::string, int>>& loads) {
    ClassData data;
    for (const int folder : {0, mission}) {
        char classes[64], tuning[64];
        std::snprintf(classes, sizeof(classes), "/missions/%02d/Class Data In%02d.txt", folder, folder);
        std::snprintf(tuning, sizeof(tuning), "/missions/%02d/build changers in%02d.txt", folder, folder);
        // Not every mission brings its own files.
        if (folder == 0 || std::ifstream(re::ci_path(game_dir + classes))) read_classes(data, game_dir + classes);
        if (folder == 0 || std::ifstream(re::ci_path(game_dir + tuning))) read_tuning(data, game_dir + tuning);
        char tech[64];
        std::snprintf(tech, sizeof(tech), "/missions/%02d/Tech%02d.csv", folder, folder);
        read_tech(data, game_dir + tech);
        char moods[64];
        std::snprintf(moods, sizeof(moods), "/missions/%02d/moods in%02d.txt", folder, folder);
        read_moods(data, game_dir + moods);
    }
    for (const auto& [command, folder] : loads) {
        char path[64];
        const char* file = command == "load_class"    ? "/missions/%02d/Class Data In%02d.txt"
                           : command == "load_builds" ? "/missions/%02d/build changers in%02d.txt"
                                                      : "/missions/%02d/moods in%02d.txt";
        std::snprintf(path, sizeof(path), file, folder, folder);
        if (command == "load_class")
            read_classes(data, game_dir + path);
        else if (command == "load_builds")
            read_tuning(data, game_dir + path);
        else
            read_moods(data, game_dir + path);
    }
    // The class data calls some of the entertainment deck otherwise than the engine does, and free pieces are "furn".
    std::vector<std::pair<std::string, std::string>> aliases = {{"room hotel_one", "room one_star_hotel"},
                                                                {"room hotel_two", "room two_star_hotel"},
                                                                {"room hotel_three", "room three_star_hotel"},
                                                                {"room shop_general", "room general_store"},
                                                                {"room shop_music", "room music_shop"},
                                                                {"room plaza_lamp", "furn lamp"},
                                                                {"furn plaza_lamp", "furn lamp"},
                                                                {"furn lab_bench", "furn bench"},
                                                                // The bars' furniture goes by the races.
                                                                {"furn rough_bar_bar", "furn spoodian_bar"},
                                                                {"furn rough_bar_table", "furn spoodian_bar_table"},
                                                                {"furn beer_bar_bar", "furn hurbish_bar"},
                                                                {"furn beer_bar_table", "furn hurbish_bar_table"},
                                                                {"furn cocktail_bar_bar", "furn flegicali_bar"},
                                                                {"furn cocktail_bar_table", "furn flegicali_bar_table"},
                                                                {"furn slug_bar_bar", "furn slug_bar"}};
    for (const std::string& type : room_type_names())
        if (room_is_furniture(type) && type != "plaza_lamp") aliases.push_back({"room " + type, "furn " + type});
    for (const auto& [script, file] : aliases) {
        const auto found = data.classes.find(file);
        if (found == data.classes.end()) continue;
        ClassValues& alias = data.classes[script] = found->second;
        // The pieces of the plaza are bought, not built.
        if (!alias.cost_to_build) alias.cost_to_build = alias.cost_to_buy_furniture;
    }
    // Body is the scuzzer's condition, nourishment its battery.
    const std::vector<int>& scutter = data.mood("MOOD_INC_DEFAULT", "scutter");
    if (scutter.size() < 5) throw std::runtime_error("the scutter's row of MOOD_INC_DEFAULT is short");
    data.scutter_wear = -scutter[1];
    data.scutter_drain = -scutter[4];
    return data;
}

}  // namespace startopia
