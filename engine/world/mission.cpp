#include "world/mission.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <utility>

#include "world/script.h"

namespace startopia {
namespace {

int number(const Words& w, size_t i) {
    size_t used = 0;
    const std::string& s = w.at(i);
    const int value = std::stoi(s, &used);
    if (used != s.size()) throw std::runtime_error("not a number in a mission script: " + s);
    return value;
}

Deck deck(const Words& w, size_t i) {
    return deck_named(lower(w.at(i)));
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
        start.portables.push_back(placed_portable(w));
    } else if (command == "load_builds" || command == "load_class" || command == "load_moods") {
        start.loads.emplace_back(command, number(w, 1));
    }
}

// The exe's table of room types (entries of 0x41 bytes from 0x785F89): the size facing north and the decks, bit 0 sub,
// bit 1 mid, bit 2 bio.
struct RoomType {
    const char* name;
    Footprint size;  // 0 x 0: of free size
    int decks;
    int number;  // in that table
    bool at_wall = false;
    int least = 0;  // a side of one of free size
};
constexpr RoomType kRoomTypes[] = {
    {"port", {4, 4}, 1, 1},
    {"collector", {6, 8}, 1, 3},
    {"collector_node", {2, 2}, 3, 4},
    {"charger", {1, 1}, 3, 12},
    {"vendor", {3, 3}, 3, 13},
    {"lavotron", {2, 3}, 3, 24},
    {"berth", {0, 0}, 1, 5},
    {"recycler", {6, 8}, 1, 9},
    {"satcom", {2, 2}, 1, 14},
    {"sick_bay", {0, 0}, 3, 6},
    {"laboratory", {0, 0}, 1, 7},
    {"dry_dock", {14, 10}, 1, 8},
    {"workshop", {7, 10}, 1, 11},
    {"brig", {0, 0}, 1, 37},
    {"securitycontrol", {11, 8}, 1, 15},
    {"cargo_bay", {4, 5}, 1, 10, true},
    {"gunner", {2, 2}, 3, 38},    // the Security Column
    {"temple", {12, 12}, 4, 40},  // the monks build it, nobody orders it
    {"viewing_gallery", {7, 6}, 2, 36, true},
    // The entertainment deck.
    {"hotel_one", {3, 4}, 2, 21},
    {"hotel_two", {5, 6}, 2, 22},
    {"hotel_three", {6, 8}, 2, 23},
    {"shop_general", {4, 3}, 2, 31},
    {"shop_music", {4, 3}, 2, 26},
    {"love_nest", {0, 0}, 2, 39},
    {"disco", {0, 0}, 2, 16, false, 4},
    {"holosuite", {6, 6}, 2, 18},
    {"orophux", {10, 10}, 2, 19},
    {"casino", {8, 9}, 2, 35},
    {"fountain", {8, 8}, 2, 41},
    {"rough_bar", {0, 0}, 2, 32, false, 6},
    {"cocktail_bar", {0, 0}, 2, 33, false, 6},
    {"beer_bar", {0, 0}, 2, 34, false, 6},
    {"slugpartment", {0, 0}, 2, 25, false, 5},
    // ponytail: in the original these are single pieces of furniture, not rooms; as rooms without a floor of their own
    // they are built, drawn and saved like everything else.
    {"plaza_bench", {3, 1}, 3, 0},  // its shape in the exe (0x412CF0)
    {"plaza_lamp", {1, 1}, 3, 0},
    {"litter_bin", {1, 1}, 3, 0},
    // What peeps admire (kAdmired): the statue, the art pieces, the peace tower and the monument, shapes 0x12-0x22.
    {"father_zeodorus", {1, 1}, 3, 0},
    {"gnmerich", {1, 1}, 3, 0},
    {"kategukhat", {3, 1}, 3, 0},
    {"legacy", {3, 1}, 3, 0},
    {"matter", {1, 1}, 3, 0},
    {"mother", {3, 3}, 3, 0},
    {"planetscape", {5, 5}, 3, 0},
    {"endeavour", {3, 1}, 3, 0},
    {"furies", {3, 3}, 3, 0},
    {"uplanter", {1, 1}, 3, 0},
    {"tower", {1, 1}, 3, 0},
    {"monument", {5, 5}, 3, 0}};

// The exe, 0x4191A0, and the mood table each piece is built with (0x5DF160).
constexpr std::pair<const char*, const char*> kAdmired[] = {{"father_zeodorus", "MOOD_INC_FURN_MONK"},
                                                            {"gnmerich", "MOOD_INC_ART_GNMERICH"},
                                                            {"kategukhat", "MOOD_INC_ART_KATEGUKHAT"},
                                                            {"legacy", "MOOD_INC_ART_LEGACY"},
                                                            {"matter", "MOOD_INC_ART_MATTER"},
                                                            {"mother", "MOOD_INC_ART_MOTHER"},
                                                            {"planetscape", "MOOD_INC_ART_PLANETSCAPE"},
                                                            {"endeavour", "MOOD_INC_ART_ENDEAVOUR"},
                                                            {"furies", "MOOD_INC_ART_FURIES"},
                                                            {"uplanter", "MOOD_INC_ART_UPLANTER"},
                                                            {"tower", "MOOD_INC_FURN_TOWER"},
                                                            {"monument", "MOOD_INC_FURN_MONUMENT"}};

const RoomType* room_type(const std::string& name) {
    for (const RoomType& type : kRoomTypes)
        if (name == type.name) return &type;
    return nullptr;
}

}  // namespace

PortablePlacement placed_portable(const std::vector<std::string>& w) {
    return {lower(w.at(1)), w.size() > 6 ? lower(w[6]) : "", number(w, 2), number(w, 3),
            deck(w, 4),     w.size() > 5 ? number(w, 5) : 0};
}

Deck deck_named(const std::string& name) {
    if (name == "sub_deck") return Deck::kSub;
    if (name == "mid_deck") return Deck::kMid;
    if (name == "bio_deck") return Deck::kBio;
    throw std::runtime_error("unknown deck " + name);
}

std::vector<std::string> room_type_names() {
    std::vector<std::string> out;
    for (const RoomType& type : kRoomTypes) out.emplace_back(type.name);
    return out;
}

bool room_known(const std::string& type) {
    return room_type(type) != nullptr;
}

int room_number(const std::string& type) {
    const RoomType* found = room_type(type);
    return found ? found->number : 0;
}

bool room_scalable(const std::string& type) {
    const RoomType* found = room_type(type);
    return found && !found->size.along;
}

bool bar_room(const std::string& type) {
    return type == "rough_bar" || type == "cocktail_bar" || type == "beer_bar" || type == "slugpartment";
}

int room_least(const std::string& type) {
    const RoomType* found = room_type(type);
    return found ? found->least : 0;
}

int hotel_stars(const std::string& type) {
    return type == "hotel_one" ? 1 : type == "hotel_two" ? 2 : type == "hotel_three" ? 3 : 0;
}

bool room_is_furniture(const std::string& type) {
    return type == "plaza_bench" || type == "plaza_lamp" || type == "litter_bin" || admired_mood(type);
}

const char* admired_mood(const std::string& type) {
    for (const auto& [piece, mood] : kAdmired)
        if (type == piece) return mood;
    return nullptr;
}

bool room_at_wall(const std::string& type) {
    const RoomType* found = room_type(type);
    return found && found->at_wall;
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

MissionStart load_mission(const std::string& game_dir, int number_of_mission, const ScriptOptions& options,
                          int player) {
    MissionStart start;
    if (number_of_mission == kSandboxMission) {
        // What a working collector holds in a sandbox (the exe, 0x4A1FA0).
        constexpr int kHolds[] = {200000, 100000, 50000};
        const auto energy = options.find("opt_energy");
        start.collector_holds = kHolds[energy == options.end() ? 1 : energy->second];
        // RESEARCH_OPTION_MODIFIER 0.5, 1, 2 and 1 for "Instant" (the exe, 0x43DB70).
        constexpr int kHalves[] = {1, 2, 4, 2};
        const auto research = options.find("opt_research");
        start.research_halves = kHalves[research == options.end() ? 1 : research->second];
    }
    bool opened = false;
    for (const ScriptBlock& block : load_mission_script(game_dir, number_of_mission, options, player)) {
        const bool camera = std::any_of(block.commands.begin(), block.commands.end(),
                                        [](const Words& w) { return lower(w[0]) == "cam_pos"; });
        if (block.label != ":autorun" && (opened || !camera)) continue;
        if (block.label != ":autorun") opened = true;
        for (const Words& w : block.commands) apply(start, w);
    }
    return start;
}

}  // namespace startopia
