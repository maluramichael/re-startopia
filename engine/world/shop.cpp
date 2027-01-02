// How a shop fills its shelves: from a crate of its goods in the pattern buffer, else out of the store of energy (the
// exe, 0x475E10 and 0x476080, tried in that order by the customer's routine 0x476F60).
#include <algorithm>

#include "world/world.h"

namespace startopia {
namespace {

struct Load {
    const char *crate, *cost;  // what a load is made of, and its price in energy without such a crate
};
constexpr Load kGeneral{"food_supply_crate", "SHOP_STOCK_RECHARGE_COST_GENERAL"};
constexpr Load kMusic{"luxury_item_crate", "SHOP_STOCK_RECHARGE_COST_MUSIC"};

// The kinds of crate are set by the exe's constructor of a shop, 0x475550.
const Load& load_for(const Room& shop) {
    return shop.at.type == "shop_music" ? kMusic : kGeneral;
}

}  // namespace

bool World::buffered(const char* crate) const {
    return std::any_of(buffer.begin(), buffer.end(), [&](const PortablePlacement& p) { return p.type == crate; });
}

// The exe, 0x403F60.
bool World::take_buffered(const char* crate) {
    const auto found =
        std::find_if(buffer.begin(), buffer.end(), [&](const PortablePlacement& p) { return p.type == crate; });
    if (found == buffer.end()) return false;
    buffer.erase(found);
    return true;
}

bool World::can_restock(const Room& shop) const {
    return buffered(load_for(shop).crate) || energy.stored >= tuned(load_for(shop).cost, 0);
}

void World::restock(Room& shop) {
    if (!take_buffered(load_for(shop).crate)) {
        const int cost = tuned(load_for(shop).cost, 0);
        energy.take(cost);
        tag_price(-cost, shop);
    }
    shop.units = stock_max(shop);
}

}  // namespace startopia
