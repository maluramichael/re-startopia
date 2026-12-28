// The numbers a mission is played with: the class data ("Class Data In<NN>.txt") and the tuning values ("build
// changers in<NN>.txt"). missions/00 holds all of them, the folder of a mission what differs. The exe names only the
// "In" class data, the "Out" file beside it is not read.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace startopia {

struct ClassValues {
    int cost_to_build = 0, running_cost_per_square = 0, cost_to_add_door = 0;
    int recycle_value = 0, cost_to_buy_furniture = 0;
    // Diseases only: their share among those vermin bring, and in per cent how often one passes on in a chat.
    int vermin_ratio = 0, contagion = 0;
};

// As the class data and the technology tree are keyed: lower case, '_' for a blank.
std::string script_word(std::string s);

struct ClassData {
    // "room collector_node", "peep salt_hog", "furn bunk", "disease spaceplague": kind and name in the words of
    // the mission scripts.
    std::map<std::string, ClassValues> classes;
    std::map<std::string, std::string> tuning;  // "COLLECTOR_NODE_SPEND" to "25"
    // "Tech<NN>.csv": per technology ("shop_music") the points its research takes and whether it can be researched.
    std::map<std::string, std::pair<int, bool>> tech;
    // "moods in<NN>.txt": per block ("MOOD_AT_BIRTH", "CUTOFF_TIRED") and kind of peep ("salt_hog") its numbers.
    std::map<std::string, std::map<std::string, std::vector<int>>> moods;
    // What a scuzzer's battery and condition lose a second: its row of MOOD_INC_DEFAULT.
    int scutter_drain = 0, scutter_wear = 0;
    // Throws if the block has no row for that kind of peep.
    const std::vector<int>& mood(const std::string& block, const std::string& peep) const;

    // All throw if the files do not name it.
    const ClassValues& room(const std::string& type) const;
    const ClassValues& furniture(const std::string& type) const;
    int number(const std::string& tuning_name) const;
    double real(const std::string& tuning_name) const;
};

// Throws if a file of missions/00 is missing or a value is not a number. loads: the script's "load_builds 90",
// "load_class 90" and "load_moods 91", read over the rest.
ClassData load_class_data(const std::string& game_dir, int mission,
                          const std::vector<std::pair<std::string, int>>& loads = {});

}  // namespace startopia
