// The application a peep hands in: name, home planet, criminal record and interests, made up from the game's word lists
// (text/<language>/PeepNames.txt, PeepStatistics.txt, hobbies.txt and data/PeepHobby/hobbies.nam) the way the original
// does it (the exe, 0x53ED30): its random numbers start at the peep's number, so a peep always says the same.
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>

namespace startopia {

struct Cv {
    std::string name, planet, crime, likes;
};

class Applications {
public:
    Applications(const std::string& game_dir, const std::string& language);

    // race: as in Peep. crime: 0 for the honest, up to 9.
    Cv of(const std::string& race, int number, int crime = 0) const;
    // The whole text of the box, with the headings, in lines divided by '\n'.
    std::string text(const std::string& race, int number, int crime = 0) const;

private:
    struct Race {
        std::array<std::vector<std::string>, 3> parts;  // of the name
        std::vector<std::string> special;               // names of their own
        std::vector<std::vector<std::string>> special_likes;
        std::vector<int> weights;  // how much it likes each hobby
    };
    const std::string& statistic(const std::string& key) const;

    std::map<std::string, Race> races_;                        // by the section in PeepNames.txt
    std::map<std::string, std::vector<std::string>> planets_;  // the same
    std::vector<std::string> hobbies_;
    std::map<std::string, std::string> statistics_;
};

}  // namespace startopia
