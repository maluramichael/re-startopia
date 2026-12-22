#include "world/mission.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <stdexcept>

#include "formats/text.h"

namespace startopia {
namespace {

using Words = std::vector<std::string>;

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Blank separated, quotes removed, ";" starts a comment.
Words words(const std::string& line) {
    Words out;
    std::string word;
    bool quoted = false;
    for (const char c : line) {
        if (c == '"') {
            quoted = !quoted;
        } else if (!quoted && c == ';') {
            break;
        } else if (!quoted && (c == ' ' || c == '\t')) {
            if (!word.empty()) out.push_back(word);
            word.clear();
        } else {
            word += c;
        }
    }
    if (!word.empty()) out.push_back(word);
    return out;
}

int number(const Words& w, size_t i) {
    size_t used = 0;
    const std::string& s = w.at(i);
    const int value = std::stoi(s, &used);
    if (used != s.size()) throw std::runtime_error("not a number in a mission script: " + s);
    return value;
}

Deck deck(const Words& w, size_t i) {
    const std::string name = lower(w.at(i));
    if (name == "sub_deck") return Deck::kSub;
    if (name == "mid_deck") return Deck::kMid;
    if (name == "bio_deck") return Deck::kBio;
    throw std::runtime_error("unknown deck " + name);
}

// The variables a script sets per race: "salt_hog_max", "salt_hog_every".
bool rate(const std::string& name, const std::string& suffix) {
    return name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// The original takes a folder only if it knows it; "data\exteriors\1" of the sandbox defaults is ignored.
void exterior(MissionStart& start, std::string path) {
    path = lower(path);
    std::replace(path.begin(), path.end(), '\\', '/');
    const auto known = [&](const char* prefix) {
        const std::string p = std::string("data/exteriors/") + prefix;
        return path.size() == p.size() + 1 && path.compare(0, p.size(), p) == 0 &&
               std::isdigit(static_cast<unsigned char>(path.back()));
    };
    if (known("torus")) start.torus = path;
    if (known("hub")) start.hub = path;
    if (known("space/")) start.space = path;
}

void apply(MissionStart& start, const Words& w) {
    const std::string command = lower(w[0]);
    if (command == "disallow" && w.size() > 2 && lower(w[1]) == "decks") {
        start.locked_decks.push_back(deck(w, 2));
    } else if (command == "set" && w.size() > 2 && lower(w[1]) == "energy") {
        start.energy = number(w, 2);
    } else if (command == "set" && w.size() == 3 && rate(lower(w[1]), "_max") && w[2][0] != '(') {
        start.most_peeps[lower(w[1]).substr(0, w[1].size() - 4)] = number(w, 2);
    } else if (command == "exterior_graphics") {
        exterior(start, w.at(1));
    } else if (command == "cam_pos") {
        start.cam_pos = {number(w, 1), number(w, 2), number(w, 3), number(w, 4), number(w, 5)};
    } else if (command == "place_room" || command == "placeroom") {
        const std::string turn = w.size() > 7 ? lower(w[7]) : "north";
        const int quarters = turn == "east" ? 1 : turn == "south" ? 2 : turn == "west" ? 3 : 0;
        start.rooms.push_back({lower(w.at(6)), number(w, 1), number(w, 2), deck(w, 5), quarters});
    } else if (command == "placeportable") {
        start.portables.push_back(
            {lower(w.at(1)), w.size() > 6 ? lower(w[6]) : "", number(w, 2), number(w, 3), deck(w, 4), number(w, 5)});
    }
}

struct Block {
    std::string label;
    std::vector<Words> commands;
};

void read_blocks(const std::string& game_dir, const std::string& file, std::vector<Block>& blocks, int depth) {
    if (depth > 4) throw std::runtime_error("mission scripts include each other: " + file);
    std::string label;
    bool inside = false;
    for (const TextLine& line : parse_text(read_file(game_dir + "/" + file))) {
        if (!line.key.empty()) continue;  // conditions
        const std::string& text = line.value;
        const size_t close = text.find('}');
        if (text[0] == '{' && close != std::string::npos) {
            std::string included = text.substr(1, close - 1);
            std::replace(included.begin(), included.end(), '\\', '/');
            read_blocks(game_dir, included, blocks, depth + 1);
            continue;
        }
        if (text[0] == ':') {
            label = lower(words(text).at(0));
            continue;
        }
        const Words w = words(text);
        if (w.empty()) continue;
        const std::string first = lower(w[0]);
        if (first == "then") {
            blocks.push_back({label, {}});
            inside = true;
        } else if (first == "end") {
            inside = false;
        } else if (inside) {
            blocks.back().commands.push_back(w);
        }
    }
}

}  // namespace

namespace {

// The exe's table of room types (entries of 0x41 bytes from 0x785F89): the size facing north and the decks, bit 0 sub,
// bit 1 mid, bit 2 bio.
struct RoomType {
    const char* name;
    Footprint size;  // 0 x 0: of free size
    int decks;
};
constexpr RoomType kRoomTypes[] = {{"port", {4, 4}, 1},    {"collector", {6, 8}, 1}, {"collector_node", {2, 2}, 3},
                                   {"charger", {1, 1}, 3}, {"vendor", {3, 3}, 3},    {"lavotron", {2, 3}, 3},
                                   {"berth", {0, 0}, 1},    {"recycler", {6, 8}, 1}, {"satcom", {2, 2}, 1},
                                   {"sick_bay", {0, 0}, 3}};

const RoomType* room_type(const std::string& name) {
    for (const RoomType& type : kRoomTypes)
        if (name == type.name) return &type;
    return nullptr;
}

}  // namespace

bool room_known(const std::string& type) {
    return room_type(type) != nullptr;
}

bool room_scalable(const std::string& type) {
    const RoomType* found = room_type(type);
    return found && !found->size.along;
}

bool room_allowed(const std::string& type, Deck deck) {
    const RoomType* found = room_type(type);
    return found && (found->decks >> static_cast<int>(deck) & 1);
}

Footprint room_footprint(const RoomPlacement& room) {
    const RoomType* type = room_type(room.type);
    if (!type) throw std::runtime_error("unknown room type " + room.type);
    if (!type->size.along) return {room.along, room.across};
    Footprint f = type->size;
    if (room.quarter_turns % 2) std::swap(f.along, f.across);
    return f;
}

MissionStart load_mission(const std::string& game_dir, int number_of_mission) {
    char file[64];
    std::snprintf(file, sizeof(file), "missions/%02d/mish%02d.txt", number_of_mission, number_of_mission);
    std::vector<Block> blocks;
    read_blocks(game_dir, file, blocks, 0);

    MissionStart start;
    bool opened = false;
    for (const Block& block : blocks) {
        const bool camera = std::any_of(block.commands.begin(), block.commands.end(),
                                        [](const Words& w) { return lower(w[0]) == "cam_pos"; });
        if (block.label != ":autorun" && (opened || !camera)) {
            for (const Words& w : block.commands) {
                if (lower(w[0]) != "placeportable" || w.size() <= 6 || lower(w[1]) != "hard_plan_crate") continue;
                const std::string content = lower(w[6]);
                const auto same = [&](const PortablePlacement& p) { return p.content == content; };
                if (std::none_of(start.portables.begin(), start.portables.end(), same) &&
                    std::none_of(start.later_plans.begin(), start.later_plans.end(), same))
                    start.later_plans.push_back(
                        {"hard_plan_crate", content, number(w, 2), number(w, 3), deck(w, 4), number(w, 5)});
                // The arrivals the same block turns on; a million is the scripts' word for never.
                for (const Words& set : block.commands) {
                    if (set.size() != 3 || lower(set[0]) != "set" || !rate(lower(set[1]), "_every") || set[2][0] == '(')
                        continue;
                    const std::string race = lower(set[1]).substr(0, set[1].size() - 6);
                    if (number(set, 2) < 1000000) start.arrivals.push_back({race, content, number(set, 2)});
                }
            }
            continue;
        }
        if (block.label != ":autorun") opened = true;
        for (const Words& w : block.commands) apply(start, w);
    }
    return start;
}

}  // namespace startopia
