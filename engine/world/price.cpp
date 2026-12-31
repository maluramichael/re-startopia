// What a visit of a room costs: the price the player sets and what a visitor pays.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "world/world.h"

namespace startopia {

// ROOM_ENERGY_USE_COST_* by the number of the type; no file of the game names the sick bay's, the exe has 200.
int World::usual_price(const Room& room) const {
    if (room.at.type == "fountain") return 0;  // the files have a 10, but nobody is asked for it (0x45A290)
    char name[32];
    std::snprintf(name, sizeof(name), "ROOM_ENERGY_USE_COST_%04d", room_number(room.at.type));
    return tuned(name, room.at.type == "sick_bay" ? 200 : 0);
}

int World::visit_price(const Room& room) const {
    return room.price < 0 ? usual_price(room) : room.price;
}

bool World::step_price(size_t room, int direction) {
    if (room >= rooms_.size()) return false;
    Room& r = rooms_[room];
    const int now = visit_price(r), next = now + direction;
    const int step = next > 200 ? 10 : next > 100 ? 5 : next > 50 ? 2 : 1;
    const int most = tuned("ROOM_ENERGY_MAXIMUM_MULTIPLIER", 2) * usual_price(r);
    r.price = std::clamp(now + direction * step, 0, std::max(0, most));
    return r.price != now;
}

// The set price in usual ones: 0 free, 1 as usual, 2 double.
float World::price_factor(const Room& room) const {
    const int usual = usual_price(room);
    return usual ? static_cast<float>(visit_price(room)) / static_cast<float>(usual) : 1.0f;
}

// The exe, 0x433300: what a visitor's score of a place is multiplied by for its price.
// ponytail: the price also shifts what 0x433A00 expects the place to do for the mood; the engine ranks by the need,
// not by that gain.
float World::price_weight(const Room& room) const {
    const float off = price_factor(room) - 1;
    const float at_the_end = off > 0 ? tuned_real("ROOM_SCORE_COST_DOUBLE", 0.7f)  // at twice the usual price
                                     : tuned_real("ROOM_SCORE_COST_ZERO", 1.4f);   // for free
    return 1 + std::abs(off) * (at_the_end - 1);
}

// The exe, 0x426810: first what the price does to the visitor's mood, then the money. 0x4A1520: from six tenths of its
// mood on it adds what is above that as a share of the price.
void World::pay(Peep& p, const Room& room, int price) {
    const float off = price_factor(room) - 1;
    const char* const felt = off > 0 ? "MOOD_COSTS_DOUBLE" : "MOOD_COSTS_ZERO";
    if (off != 0 && data_.moods.count(felt)) {
        std::vector<int> by = data_.mood(felt, p.race);
        for (int& v : by) v = static_cast<int>(std::abs(off) * static_cast<float>(v));
        change(p, by);
    }
    const int tenths = 10 * p.needs[kMind] - 6 * kNeedMost;
    for (const int amount : {price, std::max(0, tenths) * price / (10 * kNeedMost)}) {
        hand_over(p, amount);
        tag_price(amount, room);
    }
}

void World::hand_over(Peep& p, int amount) {
    p.money = std::max(-1, p.money - amount);
    energy.take(-amount);
}

}  // namespace startopia
