// The technology tree and what the laboratories do with it (docs/architecture.md, "Research").
#include <algorithm>

#include "world/world.h"

namespace startopia {
namespace {

// What analysing a thing already known leads to, and what is known along with it: the exe's table (0x4C5050).
struct Node {
    const char* name;
    std::array<const char*, 3> next;
    const char* also;
};
constexpr Node kTree[] = {
    {"scutter_level1", {"charger", "police_scutter", "scutter_level2"}, nullptr},
    {"scutter_level2", {"scutter_level3"}, nullptr},
    {"police_scutter", {"def_con"}, nullptr},
    {"industrial", {"workshop", "scutter_level1"}, nullptr},
    {"medical_supply", {"sick_bay"}, nullptr},
    {"food_supply", {"vendor"}, nullptr},
    {"hardware", {"bunk", "satcom", "docking_port"}, nullptr},
    {"luxury_item", {"love_chair", "shop_music"}, nullptr},
    {"ore", {"plaza_bench"}, nullptr},
    {"black_market_goods", {"casino"}, nullptr},
    {"alien_artifact", {"orophux"}, nullptr},
    {"junk", {"litter_bin"}, nullptr},
    {"litter", {"litter_bin"}, nullptr},
    {"projector", {}, "lab_bench"},
    {"workstation", {"microscope"}, nullptr},
    {"lab_bench", {"workstation"}, nullptr},
    {"microscope", {"replicator"}, nullptr},
    {"bunk", {}, "berths"},
    {"health_charts", {"dispenser"}, nullptr},
    {"waiting_chair", {}, "health_charts"},
    {"dispenser", {"medi_bed"}, nullptr},
    {"medi_bed", {"x_ray_machine"}, nullptr},
    {"litter_bin", {"lavotron"}, nullptr},
    {"plaza_bench", {"plaza_lamp"}, nullptr},
    {"plaza_lamp", {"fountain"}, nullptr},
    {"love_chair", {}, "love_bench"},
    {"love_bench", {}, "love_nest"},
    {"rough_bar_bar", {}, "rough_bar_table"},
    {"beer_bar_bar", {}, "beer_bar_table"},
    {"cocktail_bar_bar", {}, "cocktail_bar_table"},
    {"slug_bar_bar", {}, "slug_bar_table"},
    {"docking_port", {"dry_dock"}, nullptr},
    {"collector_node", {"collector"}, nullptr},
    {"berths", {"hotel_one"}, nullptr},
    {"sick_bay", {}, "waiting_chair"},
    {"laboratory", {}, "projector"},
    {"dry_dock", {"gallery"}, nullptr},
    {"workshop", {"cargo_bay"}, nullptr},
    {"charger", {"collector_node"}, nullptr},
    {"vendor", {"rough_bar"}, nullptr},
    {"satcom", {"laboratory"}, nullptr},
    {"def_con", {"gunner2"}, nullptr},
    {"disco", {"suites"}, nullptr},
    {"hotel_one", {"hotel_two"}, nullptr},
    {"hotel_two", {"hotel_three"}, nullptr},
    {"lavotron", {"recycler"}, nullptr},
    {"slugpartments", {}, "slug_bar_bar"},
    {"shop_music", {"shop_general"}, nullptr},
    {"shop_pooter", {"shop_army"}, nullptr},
    {"shop_curio", {"shop_sport"}, nullptr},
    {"shop_army", {"shop_curio"}, nullptr},
    {"shop_general", {"shop_pooter"}, nullptr},
    {"rough_bar", {"beer_bar"}, "rough_bar_bar"},
    {"cocktail_bar", {"slugpartments"}, "cocktail_bar_bar"},
    {"beer_bar", {"cocktail_bar"}, "beer_bar_bar"},
    {"brig", {}, "cell"},
    {"gunner2", {"brig"}, nullptr},
    {"love_nest", {"disco"}, nullptr},
};

// Known when a mission of the campaign starts (the exe, 0x4C5500), and with them all the plants (World::level).
// ponytail: the original also remembers what earlier missions have discovered; here every mission starts afresh.
constexpr const char* kKnown[] = {"industrial", "hardware",    "luxury_item", "ore",      "junk",
                                  "litter",     "food_supply", "teevee",      "lavalamp", "clock"};

// What the tree calls otherwise than the engine.
constexpr std::pair<const char*, const char*> kNames[] = {{"berth", "berths"},
                                                          {"port", "docking_port"},
                                                          {"securitycontrol", "def_con"},
                                                          {"gunner", "gunner2"},
                                                          {"waiting_couch", "waiting_chair"},
                                                          {"matter_replicator", "replicator"},
                                                          {"viewing_gallery", "gallery"},
                                                          {"father_zeodorus", "plaza_monk"},
                                                          {"tower", "plaza_tower"},
                                                          {"monument", "plaza_monument"},
                                                          {"gnmerich", "art_gnmerich"},
                                                          {"kategukhat", "art_kategukhat"},
                                                          {"legacy", "art_legacy"},
                                                          {"matter", "art_matter"},
                                                          {"mother", "art_mother"},
                                                          {"planetscape", "art_planetscape"},
                                                          {"endeavour", "art_endeavour"},
                                                          {"furies", "art_furies"},
                                                          {"uplanter", "art_uplanter"},
                                                          // Rooms the engine does not have, as the class data
                                                          // calls them: their plans can be bought and learnt.
                                                          {"army_surplus", "shop_army"},
                                                          {"curio_gift_shop", "shop_curio"},
                                                          {"computer_shop", "shop_pooter"},
                                                          {"sports_shop", "shop_sport"},
                                                          {"slugpartment", "slugpartments"},
                                                          {"holosuite", "suites"},
                                                          // The bars of the races, in the order of the exe's
                                                          // furniture classes.
                                                          {"spoodian_bar", "rough_bar_bar"},
                                                          {"spoodian_bar_table", "rough_bar_table"},
                                                          {"hurbish_bar", "beer_bar_bar"},
                                                          {"hurbish_bar_table", "beer_bar_table"},
                                                          {"flegicali_bar", "cocktail_bar_bar"},
                                                          {"flegicali_bar_table", "cocktail_bar_table"},
                                                          {"slug_bar", "slug_bar_bar"},
                                                          {"machine_that_goes_ping", "machine_that_pings"}};

// The exe's LAB_EQUIPMENT_VALUE (0x7D9E6C), and the rounds its take lasts (turk.ssm, 30 frames a second).
struct Bench {
    const char* piece;
    int value, rounds;
};
constexpr Bench kBenches[] = {{"projector", 100, 6},
                              {"workstation", 110, 5},
                              {"lab_bench", 120, 20},
                              {"microscope", 130, 6},
                              {"matter_replicator", 140, 6}};
// The exe's factors by a talent of 0 to 5 (0x77FCE8), in tenths.
constexpr int kEfficiency[6] = {1, 2, 4, 6, 8, 10};
constexpr int kMostLevel = 10;  // discovered and nine improvements

const Node* node(const std::string& name) {
    for (const Node& n : kTree)
        if (name == n.name) return &n;
    return nullptr;
}

const Bench* bench(const std::string& piece) {
    for (const Bench& b : kBenches)
        if (piece == b.piece) return &b;
    return nullptr;
}

// The light over the analyser burns until then; what has faded of it comes back over the rest of the way only.
void shine(Room& lab, int now, int until) {
    if (now > lab.shines + 1) lab.shone = now - std::max(0, Room::kShineFade - (now - lab.shines));
    lab.shines = std::max(lab.shines, until);
}

}  // namespace

std::string tech_name(const std::string& type) {
    for (const auto& [engine, tree] : kNames)
        if (type == engine) return tree;
    return type;
}

// The tech files leave out what cannot be researched and comes with another thing anyway.
bool in_tree(const std::string& tech) {
    return std::any_of(std::begin(kTree), std::end(kTree),
                       [&](const Node& n) { return tech == n.name || (n.also && tech == n.also); });
}

std::string engine_tech(const std::string& tech) {
    for (const auto& [engine, tree] : kNames)
        if (tech == tree) return engine;
    return tech;
}

int study_rounds(const std::string& piece) {
    const Bench* b = bench(piece);
    return b ? b->rounds : 0;
}

int study_points(const std::string& piece, int skill) {
    const Bench* b = bench(piece);
    return b ? b->value * kEfficiency[std::max(0, std::min(5, skill))] / 10 : 0;
}

float World::decoded(const std::string& tech) const {
    const auto found = data_.tech.find(tech);
    const auto done = studied_.find("@" + tech);
    if (found == data_.tech.end() || done == studied_.end() || found->second.first <= 0) return 0;
    return std::min(1.0f, static_cast<float>(done->second) / static_cast<float>(found->second.first));
}

int World::level(const std::string& tech) const {
    const auto found = techs_.find(tech);
    if (found != techs_.end()) return found->second;
    const auto same = [&](const char* known) { return tech.compare(1, std::string::npos, known) == 0; };
    if (std::any_of(std::begin(kKnown), std::end(kKnown), same)) return 1;
    for (int type = 0; type < kPlantTypes; ++type)
        if (same(plant_name(type))) return 1;
    return 0;
}

void World::discover(const std::string& tech) {
    if (tech.empty()) return;
    discoveries_ += !techs_.count(tech);
    techs_[tech] = std::max(techs_[tech], 1);
    // What comes along with it is known, and no discovery of its own.
    for (const Node* n = node(tech.substr(1)); n && n->also; n = node(n->also)) {
        int& along = techs_[std::string("@") + n->also];
        along = std::max(along, 1);
    }
}

void World::give_everything() {
    for (const std::string& room : room_type_names()) discover("@" + tech_name(room));
    for (const char* piece : {"lab_bench",
                              "workstation",
                              "microscope",
                              "health_charts",
                              "dispenser",
                              "medi_bed",
                              "bunk",
                              "love_chair",
                              "x_ray_machine",
                              "projector",
                              "matter_replicator",
                              "analysis_bin",
                              "scutter_level2",
                              "police_scutter",
                              "rough_bar_bar",
                              "rough_bar_table",
                              "cocktail_bar_bar",
                              "cocktail_bar_table",
                              "beer_bar_bar",
                              "beer_bar_table"})
        discover("@" + tech_name(piece));
    const auto collectors =
        std::count_if(rooms_.begin(), rooms_.end(), [](const Room& r) { return r.at.type == "collector"; });
    const int full = collector_holds_ * std::max(1, static_cast<int>(collectors));
    if (energy.stored < full) energy.take(energy.stored - full);
}

std::string World::tech_in(const std::string& type, const std::string& content) {
    if (goods(type)) return type.substr(0, type.size() - std::string("_crate").size());
    if (type == "scutter_crate") return content == kPoliceScutter ? "police_scutter" : "scutter_level" + content;
    if (type == "hard_plan_crate" || type == "furniture_plan_crate" || type == "furniture_crate")
        return tech_name(content);
    if (type == "technology_crate" && !content.empty()) return content.substr(1);
    return "";
}

std::string World::lesson(const PortablePlacement& crate) const {
    std::string name = tech_in(crate.type, crate.content);
    if (name.empty()) return "";

    const auto open = [&](const char* next) { return next && !knows(std::string("@") + next); };
    const auto researchable = [&](const std::string& tech) {
        const auto found = data_.tech.find(tech);
        return found != data_.tech.end() && found->second.second;
    };
    // The exe, 0x460C30 and 0x4C58B0. What cannot be found out itself leads on to what it stands for.
    if (!knows("@" + name)) {
        for (int step = 0; step < 4 && !researchable(name); ++step) {
            const Node* n = node(name);
            if (!n) return "";
            const auto next = std::find_if(n->next.begin(), n->next.end(), open);
            if (next == n->next.end()) return "";
            name = *next;
        }
        return researchable(name) ? name : "";
    }
    if (const Node* n = node(name))
        for (const char* next : n->next)
            if (open(next) && researchable(next)) return next;
    return level("@" + name) < kMostLevel && researchable(name) ? name : "";
}

bool World::analyse(size_t room, const PortablePlacement& crate) {
    Room& lab = rooms_.at(room);
    if (lab.at.type != "laboratory" || !lab.built() || !lab.studies.empty()) return false;
    const std::string found = lesson(crate);
    if (found.empty()) return false;
    lab.studies = found;
    lab.sample = crate;
    // What has just been put there shows for four rounds of the laboratory's (the exe, lab + 0x12D).
    shine(lab, round_, round_ + 4 * kRoundsPerSecond);
    // Technology out of its crate needs no more than one look (the exe, 0x4154DD).
    if (crate.type == "technology_crate" && !knows("@" + found)) studied_["@" + found] = data_.tech.at(found).first;
    ++revision_;
    return true;
}

// One work step of a scientist has ended (the exe, 0x43DB70 and 0x43E220).
void World::study(Peep& p, Room& lab, const std::string& piece) {
    std::string name = lab.studies;
    if (name.empty()) {
        // Without anything in the analyser it improves what is known, the least improved first (0x4C5920).
        if (p.own.empty() || level("@" + p.own) >= kMostLevel) {
            std::vector<std::string> least;
            int lowest = kMostLevel;
            for (const auto& [tech, at] : techs_) {
                const auto found = data_.tech.find(tech.substr(1));
                if (at > lowest || at >= kMostLevel || found == data_.tech.end() || !found->second.second) continue;
                if (at < lowest) least.clear(), lowest = at;
                least.push_back(tech.substr(1));
            }
            p.own = least.empty() ? "" : least[static_cast<size_t>(study_.next()) % least.size()];
        }
        name = p.own;
    }
    const auto found = data_.tech.find(name);
    if (found == data_.tech.end()) return;
    int& done = studied_["@" + name];
    done += study_points(piece, p.talent[0]) * research_halves_ / 2;  // the sandbox's research speed
    if (done < found->second.first) return;
    done = 0;
    if (knows("@" + name))
        techs_["@" + name] = std::min(kMostLevel, level("@" + name) + 1);
    else
        discover("@" + name);
    if (name == lab.studies) lab.studies.clear(), lab.found = round_;
    ++revision_;
}

// A scientist with nothing else to do goes to a piece of a laboratory, a free workstation first (the exe, 0x43E1A0).
bool World::seek_bench(Peep& p) {
    const Ways from = ways(p.deck, p.x, p.y);
    for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
        const Room& r = rooms_[static_cast<size_t>(i)];
        if (r.at.type != "laboratory" || r.at.deck != p.deck || !r.working() || way_to(from, p.deck, r) < 0) continue;
        std::vector<int> free;
        int desk = -1;
        for (int k = 0; k < static_cast<int>(r.at.fittings.size()); ++k) {
            const std::string& type = r.at.fittings[static_cast<size_t>(k)].type;
            const bool claimed = std::any_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                return o.number != p.number && o.target == i && o.place == k &&
                       (o.job == Peep::Job::kGo || o.job == Peep::Job::kUse);
            });
            if (!bench(type) || claimed) continue;
            free.push_back(k);
            if (type == "workstation") desk = k;
        }
        if (free.empty()) continue;
        p.job = Peep::Job::kGo, p.target = i, p.since = -1;
        p.place = desk >= 0 ? desk : free[static_cast<size_t>(study_.next()) % free.size()];
        return true;
    }
    return false;
}

// A round at the piece.
void World::research(Peep& p) {
    Room& lab = rooms_[static_cast<size_t>(p.target)];
    const bool there = p.place >= 0 && p.place < static_cast<int>(lab.at.fittings.size());
    if (!lab.working() || !p.resident || !there ||
        ((round_ + p.number) % kRoundsPerSecond == 0 && (ill(p) || wish(p) >= 0))) {
        p.job = Peep::Job::kIdle, p.place = -1, p.busy = 0;
        return;
    }
    const std::string piece = lab.at.fittings[static_cast<size_t>(p.place)].type;
    const int way = walk_in(p);
    if (++p.busy > way && !lab.studies.empty()) shine(lab, round_, round_);
    if (p.busy < way + study_rounds(piece)) return;
    p.busy = way;
    use(static_cast<size_t>(p.target));
    study(p, lab, piece);
}

}  // namespace startopia
