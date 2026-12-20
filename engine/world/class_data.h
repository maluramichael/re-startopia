// The numbers a mission is played with: the class data ("Class Data In<NN>.txt") and the tuning values ("build
// changers in<NN>.txt"). missions/00 holds all of them, the folder of a mission what differs. The exe names only the
// "In" class data, the "Out" file beside it is not read.
#pragma once
#include <map>
#include <string>

namespace startopia {

struct ClassValues {
    int cost_to_build = 0, running_cost_per_square = 0, cost_to_add_door = 0;
    int recycle_value = 0, cost_to_buy_furniture = 0;
};

struct ClassData {
    // "room collector_node", "peep salt_hog", "furn bunk": kind and name in the words of the mission scripts.
    std::map<std::string, ClassValues> classes;
    std::map<std::string, std::string> tuning;  // "COLLECTOR_NODE_SPEND" to "25"
    // What a scuzzer's battery and condition lose a second: its row of MOOD_INC_DEFAULT in "moods in<NN>.txt".
    int scutter_drain = 0, scutter_wear = 0;

    // All throw if the files do not name it.
    const ClassValues& room(const std::string& type) const;
    const ClassValues& furniture(const std::string& type) const;
    int number(const std::string& tuning_name) const;
    double real(const std::string& tuning_name) const;
};

// Throws if a file of missions/00 is missing or a value is not a number.
ClassData load_class_data(const std::string& game_dir, int mission);

}  // namespace startopia
