// What a visit of a room costs: the price the player sets and what a visitor pays.
#include <algorithm>
#include <cstdio>

#include "world/world.h"

namespace startopia {

// ROOM_ENERGY_USE_COST_* by the number of the type; no file of the game names the sick bay's, the exe has 200.
int World::usual_price(const Room& room) const {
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

// The exe, 0x426810 and 0x4A1520: from six tenths of its mood on a visitor adds what is above that as a share of the
// price. ponytail: a dear price keeps away only who cannot pay it, the exe also scores it (0x433300).
void World::pay(Peep& p, const Room& room, int price) {
    const int tenths = 10 * p.needs[kMind] - 6 * kNeedMost;
    for (const int amount : {price, std::max(0, tenths) * price / (10 * kNeedMost)}) {
        p.money = std::max(-1, p.money - amount);
        energy.take(-amount);
        tag_price(amount, room);
    }
}

}  // namespace startopia
