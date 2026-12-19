#include "world/world.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace startopia {
namespace {

// Numbers of the exe (docs/architecture.md, "Energy").
constexpr int kCollectorHolds = 100000;  // per working collector; a sandbox has 200000 or 50000 by difficulty
constexpr int kDrainPerRound = 40;       // COLLECTOR_DRAIN 240 a second, taken from what is stored beyond that
constexpr int kPowerRate = 8;            // ROOM_POWER_RATE
constexpr int kCollectorStrength = 16, kNodeStrength = 4;  // ENERGY_COLLECTOR(_NODE)_STRENGTH

int& cell(std::vector<int>& deck, int x, int y) {
    return deck[static_cast<size_t>(y) * kRingCells + static_cast<size_t>(x)];
}

// What a collector or node adds to the priority of a room: its strength over the distance of their middles.
int pull(const Room& room, const Room& source) {
    const int strength = source.at.type == "collector"        ? kCollectorStrength
                         : source.at.type == "collector_node" ? kNodeStrength
                                                              : 0;
    if (!strength || source.at.deck != room.at.deck) return 0;
    int dx = std::abs((room.at.x + room.size.along / 2) - (source.at.x + source.size.along / 2)) % kRingCells;
    if (dx > kRingCells / 2) dx = kRingCells - dx;
    const int dy = std::abs((room.at.y + room.size.across / 2) - (source.at.y + source.size.across / 2));
    const int distance = static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
    return (strength << 16) / std::max(distance, 1);
}

}  // namespace

World::World(const std::string& game_dir, int mission, const MissionStart& start)
    : portables(start.portables), data_(load_class_data(game_dir, mission)) {
    for (auto& deck : cells_) deck.assign(static_cast<size_t>(kRingCells) * kSegmentCellsAcross, -1);
    node_spend_ = data_.number("COLLECTOR_NODE_SPEND");
    node_seconds_ = data_.number("COLLECTOR_NODE_STORE");
    energy.stored = start.energy;
    for (const RoomPlacement& room : start.rooms) add_room(room, room_footprint(room));
}

void World::add_room(const RoomPlacement& at, Footprint size) {
    Room room;
    room.at = at;
    room.size = size;
    room.running_cost = size.along * size.across * data_.room(at.type).running_cost_per_square;

    if (at.x < 0 || at.x >= kRingCells || at.y < 0 || at.y + size.across > kSegmentCellsAcross || size.along <= 0 ||
        size.along > kRingCells || size.across <= 0)
        throw std::runtime_error("room outside the deck: " + at.type);
    std::vector<int>& deck = cells_[static_cast<size_t>(at.deck)];
    for (int y = at.y; y < at.y + size.across; ++y)
        for (int x = at.x; x < at.x + size.along; ++x)
            if (cell(deck, x % kRingCells, y) != -1) throw std::runtime_error("room on a room: " + at.type);
    for (int y = at.y; y < at.y + size.across; ++y)
        for (int x = at.x; x < at.x + size.along; ++x) cell(deck, x % kRingCells, y) = static_cast<int>(rooms_.size());
    rooms_.push_back(room);

    // Newest first among equals, as the original's object lists.
    served_.clear();
    for (size_t i = rooms_.size(); i-- > 0;) {
        rooms_[i].priority = 0;
        for (const Room& source : rooms_) rooms_[i].priority += pull(rooms_[i], source);
        served_.push_back(static_cast<int>(i));
    }
    std::stable_sort(served_.begin(), served_.end(), [this](int a, int b) {
        return rooms_[static_cast<size_t>(a)].priority > rooms_[static_cast<size_t>(b)].priority;
    });
}

const Room* World::room_at(Deck deck, int x, int y) const {
    if (x < 0 || x >= kRingCells || y < 0 || y >= kSegmentCellsAcross) return nullptr;
    const int room = cells_[static_cast<size_t>(deck)][static_cast<size_t>(y) * kRingCells + static_cast<size_t>(x)];
    return room < 0 ? nullptr : &rooms_[static_cast<size_t>(room)];
}

// The original's round, 0x4A2180 and then 0x46F4B0 for every room.
void World::step() {
    ++round_;
    const auto collectors = std::count_if(rooms_.begin(), rooms_.end(),
                                          [](const Room& r) { return r.at.type == "collector" && r.working(); });
    const int beyond = energy.stored - kCollectorHolds * static_cast<int>(collectors);
    if (beyond > 0) energy.stored -= std::min(beyond, kDrainPerRound);
    // What is stored can be drawn on as well; the running costs never take from the store.
    energy.available = energy.stored;
    energy.demand = energy.supply = 0;
    for (const int i : served_) run(rooms_[static_cast<size_t>(i)]);
}

void World::run(Room& room) {
    // An energy node (the power booster) takes its energy from the store; if that is not there it switches off.
    if (room.at.type == "collector_node" && round_ > room.next_second) {
        room.next_second = round_ + kRoundsPerSecond;  // the original's "second" is seven rounds long
        if (room.switched_on && room.working() && --room.countdown <= 0) {
            if (energy.stored >= node_spend_) {
                energy.stored -= node_spend_;
                room.countdown = node_seconds_;
            } else {
                room.switched_on = false;
                room.countdown = 0;
            }
        }
    }

    bool fed = false;
    if (room.switched_on) {
        if (room.running_cost <= 0) {
            energy.supply -= room.running_cost;
            energy.available -= room.running_cost;
            fed = true;
        } else {
            energy.demand += room.running_cost;
            fed = energy.available >= room.running_cost;
            // A room that does not get its share leaves nothing for those behind it.
            energy.available = fed ? energy.available - room.running_cost : 0;
        }
    }
    room.power = std::max(0, std::min(255, room.power + (fed ? kPowerRate : -kPowerRate)));
}

}  // namespace startopia
