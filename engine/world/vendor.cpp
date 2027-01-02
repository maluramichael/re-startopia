// The dine-o-mat's three foods (the exe: Vendor::Update 0x47D660, Peep::UseVendor 0x47DF30) and the sleepers of
// berth and motel as their windows show them (0x55A630, 0x55BE20).
#include <algorithm>
#include <numeric>

#include "world/world.h"

namespace startopia {
namespace {

// What a food is made of, how much of it one filling gives and what a serving does.
struct Source {
    const char *crate, *max, *mood;  // crate: what a filling takes out of the pattern buffer, nullptr: energy
};
constexpr Source kSources[World::kFoods] = {
    {nullptr, "VENDOR_MAX_ENERGY_LEVEL", "MOOD_INC_USE_VENDING_MACHINE_CHEAP"},
    {"food_supply_crate", "VENDOR_MAX_STOCK_LEVEL", "MOOD_INC_USE_VENDING_MACHINE"},
    {"ore_crate", "VENDOR_MAX_ORE_LEVEL", "MOOD_INC_USE_VENDING_MACHINE_EXPENSIVE"}};

}  // namespace

void World::switch_food(size_t room, Food food) {
    rooms_.at(room).feeds ^= 1 << food;
    ++revision_;
}

int World::food_max(Food food) const {
    return tuned(kSources[food].max, 100);
}

void World::stock(Room& room) {
    for (int i = 0; i < kFoods; ++i) {
        int& left = room.food[static_cast<size_t>(i)];
        if (!(room.feeds & 1 << i) || left > 0) continue;
        if (const char* crate = kSources[i].crate) {
            if (!take_buffered(crate)) continue;
        } else {
            const int cost = tuned("VENDOR_ENERGY_COST", 500);
            if (energy.stored < cost) continue;
            energy.take(cost);
            tag_price(-cost, room);
        }
        left = food_max(static_cast<Food>(i));
    }
}

// The food in stock that does the most for that race (the exe, 0x47DD70), -1: none.
int World::favourite_food(const Room& room, const std::string& race) const {
    int best = -1, most = 0;
    for (int i = 0; i < kFoods; ++i) {
        if (!(room.feeds & 1 << i) || room.food[static_cast<size_t>(i)] <= 0) continue;
        const std::vector<int>& mood = food_mood(i, race);
        const int sum = std::accumulate(mood.begin(), mood.end(), 0);
        if (best < 0 || sum > most) best = i, most = sum;
    }
    return best;
}

const std::vector<int>& World::food_mood(int food, const std::string& race) const {
    return data_.mood(kSources[food].mood, race);
}

bool World::eat(Peep& p, Room& room) {
    const int best = favourite_food(room, p.race);
    if (best < 0) return false;
    --room.food[static_cast<size_t>(best)];
    if (room.faulty) change(p, data_.mood("MOOD_INC_FOOD_POISONING", p.race));
    change(p, food_mood(best, p.race));
    return true;
}

int World::sleeper(size_t room, int place) const {
    // The exe, 0x55B710: a bunk is empty until its guest has walked up to it.
    const bool bunk = rooms_[room].at.type == "berth";
    for (const Peep& p : peeps_)
        if (p.job == Peep::Job::kUse && p.target == static_cast<int>(room) && p.place == place &&
            p.busy > (bunk ? walk_in(p) : -1))
            return p.number;
    return 0;
}

bool World::wake(int number) {
    for (Peep& p : peeps_) {
        if (p.number != number || p.job != Peep::Job::kUse || p.place < 0 || p.busy < 0) continue;
        const std::string& type = rooms_[static_cast<size_t>(p.target)].at.type;
        if (type != "berth" && !hotel_stars(type)) return false;
        p.slapped += tuned("SLAP_PEEP_LEAVE_BERTH", 60);
        return true;
    }
    return false;
}

// The exe, 0x430ED0.
void World::get_over_slap(Peep& p) {
    p.slapped = std::min(std::max(0, p.slapped - 1), tuned("SLAP_PEEP_MAXIMUM", 720));
}

}  // namespace startopia
