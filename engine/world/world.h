// The station while a mission is played, without window or renderer. It runs in rounds, six a second whatever the
// frame rate (docs/oracle.md), and every round the rooms settle their energy (docs/architecture.md, "Energy").
#pragma once
#include <array>
#include <string>
#include <vector>

#include "world/class_data.h"
#include "world/mission.h"

namespace startopia {

constexpr int kRingCells = 16 * kSegmentCellsAlong;

struct Room {
    RoomPlacement at;
    Footprint size;        // after its rotation
    int running_cost = 0;  // cells x RunningCostPerMapSquare; below zero the room supplies energy
    bool switched_on = true;
    int power = 255;                     // 0 to 255, moves by 8 a round; the room works above 127
    int priority = 0;                    // how close the energy sources are; a higher one is served first
    int next_second = 0, countdown = 0;  // energy node only: when it takes energy from the store

    bool working() const { return power > 127; }
};

struct Energy {
    int stored = 0;              // the money of the station
    int available = 0;           // what is left of this round's supply, stored energy included
    int demand = 0, supply = 0;  // running costs of this round
};

class World {
public:
    static constexpr int kRoundsPerSecond = 6;

    // The mission's rooms, portables and energy, with the numbers from the game's files.
    World(const std::string& game_dir, int mission, const MissionStart& start);

    void step();  // one round

    // A finished room that is switched on. Throws if its type has no class data or its cells are not free.
    void add_room(const RoomPlacement& at, Footprint size);

    const std::vector<Room>& rooms() const { return rooms_; }  // in the order they were added
    // x counts along the whole ring, y across the tube; nullptr if the cell is free.
    const Room* room_at(Deck deck, int x, int y) const;
    int round() const { return round_; }

    Energy energy;
    std::vector<PortablePlacement> portables;

private:
    void run(Room& room);

    ClassData data_;
    std::vector<Room> rooms_;
    std::vector<int> served_;  // indices into rooms_, in the order they get energy
    // One cell per deck, along the ring and across: the index into rooms_, -1 if free.
    std::array<std::vector<int>, 3> cells_;
    int round_ = 0;
    int node_spend_ = 0, node_seconds_ = 0;
};

}  // namespace startopia
