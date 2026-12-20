#include "world/class_data.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <stdexcept>

#include "formats/text.h"

namespace startopia {
namespace {

std::string script_word(std::string s) {
    for (char& c : s) c = c == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

void read_classes(ClassData& data, const std::string& path) {
    for (const TextLine& line : parse_text(read_file(path))) {
        const size_t blank = line.section.find(' ');
        if (blank == std::string::npos || line.key.empty()) continue;
        const std::string kind = script_word(line.section.substr(0, blank));
        if (kind != "room" && kind != "peep" && kind != "furn") continue;
        ClassValues& values = data.classes[kind + " " + script_word(line.section.substr(blank + 1))];
        int* field = line.key == "CostToBuild"               ? &values.cost_to_build
                     : line.key == "RunningCostPerMapSquare" ? &values.running_cost_per_square
                     : line.key == "CostToAddDoor"           ? &values.cost_to_add_door
                     : line.key == "RecycleValue"            ? &values.recycle_value
                     : line.key == "CostToBuyFurniture"      ? &values.cost_to_buy_furniture
                                                             : nullptr;
        if (field) *field = std::stoi(line.value);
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

// The block under "MOOD_INC_DEFAULT" has a line per kind of peep, "mind body soul love nourishment ... (name)".
void read_moods(ClassData& data, const std::string& path) {
    std::ifstream in(path);
    bool defaults = false;
    for (std::string line; std::getline(in, line);) {
        if (line.rfind("MOOD_", 0) == 0) defaults = line.rfind("MOOD_INC_DEFAULT", 0) == 0;
        int mind = 0, body = 0, soul = 0, love = 0, nourishment = 0;
        if (defaults && script_word(line).find("(scutter)") != std::string::npos &&
            std::sscanf(line.c_str(), "%d %d %d %d %d", &mind, &body, &soul, &love, &nourishment) == 5) {
            data.scutter_wear = -body;
            data.scutter_drain = -nourishment;
        }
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

ClassData load_class_data(const std::string& game_dir, int mission) {
    ClassData data;
    for (const int folder : {0, mission}) {
        char classes[64], tuning[64];
        std::snprintf(classes, sizeof(classes), "/missions/%02d/Class Data In%02d.txt", folder, folder);
        std::snprintf(tuning, sizeof(tuning), "/missions/%02d/build changers in%02d.txt", folder, folder);
        // Not every mission brings its own files.
        if (folder == 0 || std::ifstream(game_dir + classes)) read_classes(data, game_dir + classes);
        if (folder == 0 || std::ifstream(game_dir + tuning)) read_tuning(data, game_dir + tuning);
        char moods[64];
        std::snprintf(moods, sizeof(moods), "/missions/%02d/moods in%02d.txt", folder, folder);
        read_moods(data, game_dir + moods);
    }
    return data;
}

}  // namespace startopia
