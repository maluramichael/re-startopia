// The station while a mission is played, without window or renderer. It runs in rounds, six a second whatever the
// frame rate (docs/oracle.md), every round the rooms settle their energy and the scuzzers do their work
// (docs/architecture.md, "Energy" and "Scuzzers").
#pragma once
#include <array>
#include <optional>
#include <string>
#include <vector>

#include "world/class_data.h"
#include "world/mission.h"

namespace startopia {

constexpr int kRingCells = 16 * kSegmentCellsAlong;
constexpr int kBufferSlots = 10;  // of the pattern buffer
// A room takes this much work a cell of its floor; a scuzzer does SCUTTER_BUILD_RATE (15) x 4 of it a round.
constexpr int kWorkPerCell = 255, kWorkPerRound = 60;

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
    int work = 0, work_needed = 0;       // what the scuzzers have built of it, and what that takes
    int wear = 0;                        // 0 to 65535, comes with use

    bool built() const { return work >= work_needed; }
    bool working() const { return built() && power > 127; }
};

// A droid. It walks from cell to cell of its deck, around rooms and crates.
struct Scuzzer {
    enum class Job { kIdle, kCharge, kCarry, kBuild, kRepair, kClean };
    Deck deck = Deck::kSub;
    int x = 0, y = 0;            // the cell it is in or walking into
    int from_x = 0, from_y = 0;  // the cell it comes from
    int walked = 0;              // rounds of that step behind it
    int heading = 0;             // 2048 per turn, 0 towards +y
    Job job = Job::kIdle;
    int target = -1;  // room (charge, build, repair), or the number of the litter or the carry order
    int busy = 0;     // rounds spent at the job
    int battery = 0, condition = 0;
    std::optional<PortablePlacement> load;  // the crate it carries
};

struct Litter {
    int number = 0;
    Deck deck = Deck::kSub;
    int x = 0, y = 0;
};

struct Energy {
    int stored = 0;              // the money of the station
    int available = 0;           // what is left of this round's supply, stored energy included
    int demand = 0, supply = 0;  // running costs of this round
};

class World {
public:
    static constexpr int kRoundsPerSecond = 6;
    // ponytail: the scuzzers' speed is not measured in the original; a cell in two rounds looks like it.
    static constexpr int kRoundsPerCell = 2;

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
    // The hard plan crate in buffer[slot] becomes its room, at no cost, for the scuzzers to build. A scuzzer crate
    // becomes a scuzzer on the free cell. false if the crate is neither or there is no place for it.
    bool unpack(size_t slot, int x, int y, Deck deck, int quarter_turns);
    // Finished rooms of one type: the mission's port_count, berth_count, lavotron_count, vendor_count, charger_count.
    int count(const std::string& type) const;
    // The mission's scutter_count.
    int scutter_count() const { return static_cast<int>(scuzzers_.size()); }
    const std::vector<Scuzzer>& scuzzers() const { return scuzzers_; }

    // Somebody used the room: it wears, and a scuzzer repairs it from FURNITURE_DETERIORATION_FIXIT on.
    void use(size_t room);
    // Somebody dropped litter, for a scuzzer to clean up.
    void drop_litter(Deck deck, int x, int y);
    const std::vector<Litter>& litter() const { return litter_; }
    // A scuzzer is to take the crate portables[portable] to that cell. false if the cell is not free.
    bool carry(size_t portable, Deck deck, int x, int y);
    // Grows whenever rooms, crates or litter look different.
    int revision() const { return revision_; }
    // Doors or bunks in all finished rooms: the mission's bunk_count.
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
    // A crate to be carried: where it stands and where it has to go.
    struct Order {
        int number = 0;
        Deck deck = Deck::kSub;
        int x = 0, y = 0, to_x = 0, to_y = 0;
    };
    struct Ways;  // from one cell to all others of its deck

    void run(Room& room);
    bool afford(int cost);
    void next_plan();
    void finished(const Room& room);
    void reorder();
    void add_site(const RoomPlacement& at);

    // scuzzers.cpp
    void run(Scuzzer& s);
    bool blocked(Deck deck, int x, int y) const;
    Ways ways(Deck deck, int x, int y) const;
    std::vector<int> places(const Scuzzer& s) const;
    bool wanted(const Scuzzer& s) const;
    bool low(const Scuzzer& s) const;
    bool charger_ready(Deck deck) const;
    void forget_orders(const PortablePlacement& crate);
    void choose(Scuzzer& s);
    void work(Scuzzer& s);

    ClassData data_;
    std::vector<Deck> locked_;
    std::vector<PortablePlacement> later_plans_;
    bool bunks_wanted_ = false;  // the script waits for five bunks before it sets the next plan down
    std::vector<Room> rooms_;
    std::vector<Scuzzer> scuzzers_;
    std::vector<Litter> litter_;
    std::vector<Order> orders_;
    int numbers_ = 0;  // handed out to litter and orders
    int revision_ = 0;
    std::vector<int> served_;  // indices into rooms_, in the order they get energy
    // One cell per deck, along the ring and across: the index into rooms_, -1 if free.
    std::array<std::vector<int>, 3> cells_;
    int round_ = 0;
    int node_spend_ = 0, node_seconds_ = 0;
};

}  // namespace startopia
