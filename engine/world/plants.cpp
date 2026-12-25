// Trees, bushes and water plants of the bio deck and the Karmaramas who put them there (docs/architecture.md,
// "Pflanzen und Ernte").
#include <algorithm>
#include <cstdio>

#include "world/world.h"

namespace startopia {
namespace {

// The crates a full plant leaves behind, as the numbers of the goods, 0: no second one (the exe, the table that
// 0x41B920 fills).
constexpr std::array<std::array<int, 2>, kPlantTypes> kYield{
    {{1, 10}, {10, 0}, {3, 1}, {3, 0}, {3, 2}, {1, 0}, {3, 8}, {6, 0}, {2, 1}, {6, 0}, {3, 1},
     {8, 0},  {1, 2},  {2, 0}, {3, 1}, {8, 0}, {3, 6}, {3, 0}, {2, 0}, {8, 0}, {6, 0}}};
// What a scientist of that skill does in a round (0x77FCE8); the Karmarama's planting takes (1 - this) x 500 rounds.
constexpr float kEfficiency[] = {0.1f, 0.2f, 0.4f, 0.6f, 0.8f, 1.0f};
constexpr int kPlantRounds = 500, kShortestPlanting = 18;
constexpr int kRush = 18, kWeeds = 19, kLily = 20;

const char* goods_type(int number) {
    switch (number) {
        case 1:
            return "industrial_crate";
        case 2:
            return "medical_supply_crate";
        case 3:
            return "food_supply_crate";
        case 6:
            return "luxury_item_crate";
        case 8:
            return "black_market_goods_crate";
        case 10:
            return "alien_artifact_crate";
        default:
            return nullptr;
    }
}

}  // namespace

const char* plant_name(int type) {
    static constexpr const char* kNames[kPlantTypes] = {
        "tree_ltlm", "bush_ltlm", "tree_mtlm", "bush_mtlm", "tree_htlm",    "bush_htlm",   "tree_ltmm",
        "bush_ltmm", "tree_mtmm", "bush_mtmm", "tree_htmm", "bush_htmm",    "tree_lthm",   "bush_lthm",
        "tree_mthm", "bush_mthm", "tree_hthm", "bush_hthm", "water_rushes", "water_weeds", "water_lily"};
    return kNames[type];
}

std::array<const char*, 2> plant_yield(int type) {
    const std::array<int, 2>& goods = kYield[static_cast<size_t>(type)];
    return {goods_type(goods[0]), goods_type(goods[1])};
}

float World::plant_tuning(const char* name, float otherwise) const {
    return data_.tuning.count(name) ? static_cast<float>(data_.real(name)) : otherwise;
}

// The exe, 0x44D150, four rounds in one.
float World::plant_growth(int type, int x, int y) const {
    // Every improvement of the plant's technology raises the fastest it grows.
    const int improved = std::max(0, level(std::string("@") + plant_name(type)) - 1);
    const float most = plant_tuning("TREE_GROW_MAX", 0.0003f) +
                       static_cast<float>(improved) * plant_tuning("TREE_RESEARCH_MODIFIER", 0.00001f);
    const float least = plant_tuning("TREE_GROW_MIN", -0.0003f);
    float rate = least;
    if (room_at(Deck::kBio, x, y)) {
        rate = plant_tuning("TREE_DEATH_BY_CONCRETE", -0.002f);
    } else {
        const LandCell& c = land_.at(x, y);
        if (c.water > plant_tuning("TREE_WATER_RUSH_LOWEST", 234)) {
            const bool weeds = c.water > plant_tuning("TREE_WATER_WEED_HIGHEST", 340) && type == kWeeds;
            if (c.water <= plant_tuning("TREE_WATER_WEED_LOWEST", 500) && (weeds || type == kLily)) rate = most;
        } else if (c.water > plant_tuning("TREE_WATER_RUSH_HIGHEST", 22)) {
            if (type == kRush) rate = most;
        } else if (type < kRush) {
            const float score = climate_scores(c.temperature, c.humidity)[static_cast<size_t>(type / 2)];
            const float low = plant_tuning("TREE_NO_CHANGE_MIN", 40), high = plant_tuning("TREE_NO_CHANGE_MAX", 150);
            const float worst = plant_tuning("TREE_WORST", 30), perfect = plant_tuning("TREE_PERFECT", 200);
            if (score < low)
                rate = score > worst ? least / (low - worst) * (low - score) : least;
            else if (score > high)
                rate = score < perfect ? most / (perfect - high) * (score - high) : most;
            else
                rate = 0;
        }
        char scaler[32];
        std::snprintf(scaler, sizeof(scaler), "TREE_GROW_SCALERS_%04d", type);
        rate *= plant_tuning(scaler, 1);
    }
    return rate * 4;
}

// The exe, 0x44C7A0 and 0x44CB80: every second cell in both directions, not along the walls, nothing on it or next to
// it.
bool World::plantable(int x, int y) const {
    if ((x & 1) || (y & 1) || y < 1 || y > 30 || !span(Deck::kBio).has(segment_of(x))) return false;
    if (blocked(Deck::kBio, x, y) || blocked(Deck::kBio, x - 1, y) || blocked(Deck::kBio, x + 1, y) ||
        blocked(Deck::kBio, x, y - 1) || blocked(Deck::kBio, x, y + 1))
        return false;
    return std::none_of(plants_.begin(), plants_.end(), [&](const Plant& p) { return p.x == x && p.y == y; });
}

bool World::sow(int type, int x, int y, int heading) {
    if (type < 0 || type >= kPlantTypes || !plantable(x, y)) return false;
    Plant p;
    p.number = ++numbers_;
    p.type = type, p.x = x, p.y = y, p.heading = heading;
    const float spread = plant_tuning("TREE_SIZE_VARIATION", 0.2f);
    p.full = 1 - spread + spread * static_cast<float>(sow_.next() % 0x4000) / 0x3FFF;
    plants_.push_back(p);
    ++revision_;
    return true;
}

bool World::mark_harvest(size_t plant) {
    if (plant >= plants_.size()) return false;
    plants_[plant].harvest = !plants_[plant].harvest;
    return true;
}

int World::plant_count(const std::string& name) const {
    return static_cast<int>(
        std::count_if(plants_.begin(), plants_.end(), [&](const Plant& p) { return name == plant_name(p.type); }));
}

// The crates of the plant land on the free cells around it (the exe, 0x41C900), and everybody has a mood about it.
void World::harvest(const Plant& plant) {
    for (const char* type : plant_yield(plant.type)) {
        if (!type) continue;
        // assumption: the nearest free cell, ring by ring; the exe's spots are not read.
        bool down = false;
        for (int far = 0; far < 4 && !down; ++far)
            for (int dy = -far; dy <= far && !down; ++dy)
                for (int dx = -far; dx <= far && !down; ++dx)
                    if (free_cell(Deck::kBio, plant.x + dx, plant.y + dy)) {
                        add_portable({type, "", plant.x + dx, plant.y + dy, Deck::kBio});
                        down = true;
                    }
    }
    for (Peep& p : peeps_) change(p, data_.mood("MOOD_INC_HARVEST_PLANT", p.race));
}

// The exe, 0x44CD10: every fourth round a plant grows by what its spot gives, in between it goes on by the same step.
void World::grow() {
    const float grown = plant_tuning("TREE_GROWTO", 0.6f);
    for (size_t i = 0; i < plants_.size();) {
        Plant& p = plants_[i];
        const float older = p.before;
        p.before = p.size;
        if (((round_ + p.number) & 3) == 0 || p.size <= 0.1f)
            p.size += plant_growth(p.type, p.x, p.y);
        else
            p.size += p.size - older;
        if (p.size > p.full) {
            p.size = p.full;
            if (p.harvest) {
                const Plant gone = p;
                plants_.erase(plants_.begin() + static_cast<std::ptrdiff_t>(i));
                harvest(gone);
                ++revision_;
                continue;
            }
        }
        if (p.size <= 1e-9f) {
            plants_.erase(plants_.begin() + static_cast<std::ptrdiff_t>(i));
            ++revision_;
            continue;
        }
        // state: up to 1 while it grows up, above it while it withers.
        if (p.state < 1)
            p.state = std::min(1.0f, p.size / (grown * p.full));
        else if (p.size < p.before || p.state > 1)
            p.state = std::max(1.0f, 2 - (2 - p.state) * p.size / p.before);
        ++i;
    }
}

// The exe, 0x41C180: to a spot a few cells away on the bio deck, and there one of the plants that would grow on it,
// more often a bush than a tree.
void World::garden(Peep& p) {
    const auto stop = [&p] { p.job = Peep::Job::kIdle; };
    // A need comes first.
    if ((round_ + p.number) % kRoundsPerSecond == 0 && (ill(p) || wish(p) >= 0)) return stop();
    if (p.deck != Deck::kBio) {
        if (locked(Deck::kBio) || ride(p, Deck::kBio) < 0) stop();
        return;
    }
    if (p.target < 0) {
        const int x = (p.x + sow_.next() % 9 - 4) & ~1;
        const int y = std::max(2, std::min(30, (p.y + sow_.next() % 9 - 4) & ~1));
        if (plantable(x, y)) p.target = grid_cell(x, y), p.busy = 0;
        return;  // else another one in the next round
    }
    const int x = grid_x(p.target), y = grid_y(p.target);
    if (p.busy == 0) {
        const int there = approach(p, {p.target});
        if (there < 0) stop();
        if (there <= 0) return;
    }
    if (!plantable(x, y)) return stop();
    const int skill = std::max(0, std::min(5, p.talent[0]));
    const float rounds = (1 - kEfficiency[skill]) * kPlantRounds;
    if (++p.busy < std::max(kShortestPlanting, static_cast<int>(rounds))) return;
    int chosen = -1, fit = 0;
    const float enough = plant_tuning("TREE_GROW_SUITABLE", 0);
    for (int type = 0; type < kPlantTypes; ++type)
        if (plant_growth(type, x, y) > enough && sow_.next() % ++fit == 0) chosen = type;
    if (chosen >= 0 && chosen < kRush) {
        const bool tree = sow_.next() % 100 < (skill + 1) * plant_tuning("KARMA_PLANT_CHANCE_UNIT", 5);
        chosen = tree ? chosen & ~1 : chosen | 1;
    }
    if (chosen >= 0 && sow(chosen, x, y, sow_.next() & 2047)) change(p, data_.mood("MOOD_INC_WORK", p.race));
    stop();
}

}  // namespace startopia
