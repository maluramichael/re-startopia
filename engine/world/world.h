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
constexpr int kBufferSlots = 10;  // of the pattern buffer

// The cells a door or a piece of furniture takes: one, or two for a bunk (the pod, then its entrance).
std::vector<std::array<int, 2>> fitting_cells(const Fitting& piece);
// Whether the piece has a place in the plan beside what is in it: every cell inside and free, a door on its wall.
bool can_fit(const RoomPlacement& room, const Fitting& piece);
// A door and a bunk at least.
bool furnished(const RoomPlacement& room);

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

    // Whether the player may build there (docs/architecture.md, "Building").
    bool can_place(const RoomPlacement& at) const;
    // A floor cell of the segment with no room, lift or crate on it: a crate can be put down there.
    bool free_cell(Deck deck, int x, int y) const;
    // The crate portables[portable] goes into the pattern buffer. false if that is full.
    bool beam_in(size_t portable);
    // The crate in buffer[slot] goes back onto the floor. false if the cell is not free.
    bool put_down(size_t slot, Deck deck, int x, int y);
    // The hard plan crate in buffer[slot] becomes its room, at no cost. false if it is none or the room does not fit.
    bool unpack(size_t slot, int x, int y, Deck deck, int quarter_turns);
    // Rooms of one type: the mission's port_count, berth_count, lavotron_count, vendor_count, charger_count.
    int count(const std::string& type) const;
    // Doors or bunks in all rooms: the mission's bunk_count.
    int fitted(const std::string& type) const;

    // Rooms of free size. The energy their contents cost beyond what is in before; what goes brings its recycle value.
    int price(const std::vector<Fitting>& after, const std::vector<Fitting>& before = {}) const;
    // The hard plan crate in buffer[slot] becomes the room `plan`, for the price of its contents. false if the crate is
    // none for it, the room does not fit, is not furnished, or the energy is not there.
    bool build(size_t slot, const RoomPlacement& plan);
    // New contents for the standing room rooms()[room]. false under the same conditions.
    bool refit(size_t room, const std::vector<Fitting>& fittings);

    const std::vector<Room>& rooms() const { return rooms_; }  // in the order they were added
    // x counts along the whole ring, y across the tube; nullptr if the cell is free.
    const Room* room_at(Deck deck, int x, int y) const;
    int round() const { return round_; }

    Energy energy;
    std::vector<PortablePlacement> portables;  // the crates on the floor
    std::vector<PortablePlacement> buffer;     // and those in the pattern buffer

private:
    void run(Room& room);
    bool afford(int cost);
    void next_plan();

    ClassData data_;
    std::vector<Deck> locked_;
    std::vector<PortablePlacement> later_plans_;
    bool bunks_wanted_ = false;  // the script waits for five bunks before it sets the next plan down
    std::vector<Room> rooms_;
    std::vector<int> served_;  // indices into rooms_, in the order they get energy
    // One cell per deck, along the ring and across: the index into rooms_, -1 if free.
    std::array<std::vector<int>, 3> cells_;
    int round_ = 0;
    int node_spend_ = 0, node_seconds_ = 0;
};

}  // namespace startopia
