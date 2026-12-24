#include <re/ci_path.h>

#include "world/cv.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>

#include "core/bytes.h"
#include "formats/text.h"
#include "platform/files.h"
#include "world/effects.h"

namespace startopia {
namespace {

// One in so many has a name of its own (the exe's PEEPHOBBY_SPECIAL_NAMES).
constexpr int kSpecialNames = 50;
constexpr int kPlanets = 19, kCrimes = 10;

struct Known {
    const char *race, *section, *planet;
    int hobbies;  // which of the lists in hobbies.nam
    int id;       // the exe's number of the race
};
// The order of the lists is that of the exe's loader (0x53D6B0).
constexpr Known kKnown[] = {{"salt_hog", "groulien salthog", "Salthog", 4, 5},
                            {"grey", "grey", "Grey", 2, 6},
                            {"gor", "kasgorvian", "Gor", 1, 7},
                            {"targ", "thyorian grekka targ", "Targ", 6, 8},
                            {"karmarama", "karmarama", "Karmarama", 3, 9},
                            {"zedem_monk", "zedem", "Zedem", 8, 10},
                            {"turraken", "turraken", "Turraken", 7, 11},
                            {"siren", "siren", "Siren", 5, 12},
                            {"gem_slug", "gemslug", "Gemslug", 0, 14}};
constexpr int kHobbyLists = 9;

const Known* known(const std::string& race) {
    const auto found =
        std::find_if(std::begin(kKnown), std::end(kKnown), [&](const Known& k) { return race == k.race; });
    return found == std::end(kKnown) ? nullptr : &*found;
}

// Letters and digits in lower case: how a hobby and its key in hobbies.txt are compared.
std::string bare(const std::string& s) {
    std::string out;
    for (const unsigned char c : s)
        if (std::isalnum(c)) out += static_cast<char>(std::tolower(c));
    return out;
}

// parse_text() drops the blanks in front, but in the names they part the first name from the second.
std::vector<std::string> lines_of(const std::string& path) {
    std::vector<std::string> out;
    std::ifstream in(re::ci_path(path), std::ios::binary);
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && (line.back() == '\r' || line.back() == '\t')) line.pop_back();
        if (!line.empty() && line.compare(0, 2, "//") != 0) out.push_back(line);
    }
    return out;
}

}  // namespace

Applications::Applications(const std::string& game_dir, const std::string& language) {
    const auto file = [&](const char* name) { return text_file(game_dir, language, name); };
    Race* race = nullptr;
    int part = -1;
    for (const std::string& line : lines_of(file("PeepNames.txt"))) {
        if (line.front() == '[' && line.back() == ']') {
            const std::string section = line.substr(1, line.size() - 2);
            if (section.size() == 1 && section[0] >= '1' && section[0] <= '3')
                part = section[0] - '1';
            else if (section == "special name")
                part = 3;
            else if (section == "special hobby")
                part = 4;
            else
                race = &races_[section], part = -1;
        } else if (race && part >= 0 && part < 3) {
            race->parts[static_cast<size_t>(part)].push_back(line);
        } else if (race && part == 3) {
            race->special.push_back(line);
            race->special_likes.emplace_back();
        } else if (race && part == 4 && !race->special.empty() && race->special_likes.back().size() < 3) {
            race->special_likes.back().push_back(line);
        }
    }
    if (path_exists(file("PeepStatistics.txt")))
        for (const TextLine& line : parse_text(read_file(file("PeepStatistics.txt"))))
            statistics_[line.key] = line.value;

    // The files name fewer planets for some; the exe fills the rest up with those before, each time from the same
    // start.
    for (const Known& k : kKnown) {
        std::vector<std::string>& planets = planets_[k.section];
        for (int i = 0; i < kPlanets; ++i) {
            char key[32];
            std::snprintf(key, sizeof(key), "%sPlanet%02d", k.planet, i);
            std::string name = statistic(key);
            if (name.empty() && i > 0) {
                Random random{static_cast<uint32_t>(k.id)};
                name = planets[static_cast<size_t>(random.next(0x7FFF) % i)];
            }
            planets.push_back(name);
        }
    }

    const std::string likes = game_dir + "/data/PeepHobby/hobbies.nam";
    if (!std::ifstream(re::ci_path(likes))) return;
    const Bytes data = read_file(likes);
    Reader in(data);
    std::vector<std::vector<int>> lists;
    for (int i = 0; i < kHobbyLists; ++i) {
        std::vector<int>& weights = lists.emplace_back(in.count(4));
        for (int& w : weights) w = in.get<int32_t>();
        in.take(size_t{in.count(4)} * 4);  // which of the lists it is, once more
    }
    std::map<std::string, std::string> translated;
    if (path_exists(file("hobbies.txt")))
        for (const TextLine& line : parse_text(read_file(file("hobbies.txt"))))
            translated.emplace(bare(line.key), line.value);
    for (uint32_t left = in.count(4); left > 0; --left) {
        const uint32_t length = in.count(1);
        const std::string name(reinterpret_cast<const char*>(in.take(length)), length);
        const auto found = translated.find(bare(name));
        hobbies_.push_back(found == translated.end() ? name : found->second);
    }
    for (const Known& k : kKnown) races_[k.section].weights = lists[static_cast<size_t>(k.hobbies)];
}

const std::string& Applications::statistic(const std::string& key) const {
    static const std::string none;
    const auto found = statistics_.find(key);
    return found == statistics_.end() ? none : found->second;
}

Cv Applications::of(const std::string& name, int number, int crime) const {
    Cv out;
    const Known* k = known(name);
    if (!k || !races_.count(k->section)) return out;
    const Race& race = races_.at(k->section);
    Random random{static_cast<uint32_t>(number) & 0xFFFF};
    const auto draw = [&](size_t many) { return static_cast<size_t>(random.next(0x7FFF)) % many; };
    const auto planet = [&] { out.planet = planets_.at(k->section)[draw(kPlanets)]; };
    const auto record = [&] {
        char key[32];
        std::snprintf(key, sizeof(key), "Criminal%02d",
                      std::clamp(crime, 0, 9) * kCrimes + static_cast<int>(draw(kCrimes)));
        out.crime = statistic(key);
    };
    if (draw(kSpecialNames) == 0 && !race.special.empty()) {
        const size_t which = draw(race.special.size());
        out.name = race.special[which];
        for (const std::string& like : race.special_likes[which]) out.likes += (out.likes.empty() ? "" : "; ") + like;
        record();
        planet();
        return out;
    }
    for (const std::vector<std::string>& part : race.parts)
        if (!part.empty()) out.name += part[draw(part.size())];
    int sum = 0;
    for (const int w : race.weights) sum += w;
    // One to three different ones.
    std::vector<size_t> chosen;
    const size_t offered =
        static_cast<size_t>(std::count_if(race.weights.begin(), race.weights.end(), [](int w) { return w > 0; }));
    const size_t wanted = std::min(draw(3) + 1, offered);
    while (chosen.size() < wanted) {
        int at = static_cast<int>(draw(static_cast<size_t>(sum)));
        size_t i = 0;
        while (at >= race.weights[i]) at -= race.weights[i++];
        if (i >= hobbies_.size()) break;
        if (std::find(chosen.begin(), chosen.end(), i) == chosen.end()) chosen.push_back(i);
    }
    for (const size_t i : chosen) out.likes += (out.likes.empty() ? "" : "; ") + hobbies_[i];
    planet();
    record();
    return out;
}

std::string Applications::text(const std::string& race, int number, int crime) const {
    const Cv cv = of(race, number, crime);
    return statistic("Application") + "  " + cv.name + "\n\n" + statistic("HomePlanet") + "  " + cv.planet + "\n\n" +
           statistic("Criminal") + "  " + cv.crime + "\n\n" + statistic("Likes") + "  " + cv.likes;
}

}  // namespace startopia
