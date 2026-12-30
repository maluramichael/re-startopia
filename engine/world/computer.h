// The thinking of a computer administrator after the original's ComputerPlayer (0x4C6D00) and its CThought classes
// (docs/engine/missions.md, "Computer administrators"). It plays on its own World and answers its own traders.
#pragma once
#include <array>
#include <string>
#include <utility>
#include <vector>

#include "world/floor.h"  // LevelRandom
#include "world/world.h"

namespace startopia {

class MissionRun;

class Computer {
public:
    // race: what it is itself; a karmarama minds its bio deck more (the exe, ComputerPlayer +0x1B8AA).
    Computer(uint32_t seed, std::string race) : dice_{seed}, war_dice_{seed + 50}, race_(std::move(race)) {}

    // One round: AI_THINKS_PER_TURN thoughts, and with each a look at one of the things it wants to pay for.
    void think(World& world, MissionRun& script);
    void archive(Archive& a);

private:
    enum class Thought {
        kLookAround,  // CThoughtFindSomethingToDo
        kEnergy,      // CThoughtConsiderEnergy
        kExamine,     // CThoughtExamineAnything
        kBuild,       // name: the room
        kUseCrate,    // name: what the crate holds, a: the crate's place in kCrates
        kMoreRoom,    // a: the deck
        kHire,        // name: the race
        kDroids,      // CThoughtNeedMoreScutters
        kHygiene,     // CThoughtNeedHygiene
        kBio,         // CThoughtConsiderBioDeck
        kKnownRooms,  // CThoughtPeruseDiscoveredRooms
        kTrader,      // CThoughtConsiderTrader
        kHostile,     // CThoughtBeHostile
        kWeapons      // CThoughtNeedWeapons, a: the cell along the ring times 3 plus the deck
    };
    struct Idea {
        Thought what = Thought::kLookAround;
        std::string name;
        int a = 0;
    };
    // What waits for the money (the original's actions, 0x4D4EB0).
    enum class Purchase { kSegment, kHire, kPlace, kMake, kBuy };
    struct Wish {
        Purchase what = Purchase::kSegment;
        std::string name;  // the race or room, kBuy: what the crate holds
        int a = 0;         // kSegment: the deck that is short of room, kBuy: the crate's place in kCrates
    };
    struct Worth {
        int priority = 0, price = 0;
    };

    int draw(int below) { return dice_.next() % below; }
    void queue(Thought what, const std::string& name = "", int a = 0, int times = 1);
    void wish(Purchase what, const std::string& name, int a = 0);
    void drop(size_t wish);
    // What it can spend without touching its reserve (0x4C5EC0).
    static int afford(const World& world);
    void act(World& world, const Idea& idea, MissionRun& script);
    // A look at one wish; the best one seen is paid for when its turn comes again.
    void shop(World& world, MissionRun& script);
    // false: it has no use for it any more. price < 0: not yet.
    bool weigh(const World& world, const MissionRun& script, const Wish& w, Worth& worth) const;
    bool pay(World& world, MissionRun& script, const Wish& w);

    void look_around(World& world);
    void energy(World& world);
    void examine(World& world);
    void examine_peep(const World& world);
    void examine_room(World& world);
    void build(const World& world, const std::string& room);
    // room_plan on the sub deck or the mid deck. What found no spot is not looked for again until a room or a segment
    // comes or goes, or a minute has passed: the search over a full deck is what costs time.
    std::optional<RoomPlacement> plan(const World& world, const std::string& room);
    void use_crate(World& world, const std::string& content, const std::string& type);
    void bio(World& world);
    void trade(World& world, MissionRun& script);
    // War (the exe's CThoughtBeHostile 0x4C7E20 and the war states of CActionExpandSegment 0x4D2B80).
    void hostile(World& world, MissionRun& script);
    void need_breacher(World& world, MissionRun& script);
    void attack(World& world, World& theirs, int n);
    // A neighbour it may go to war with, or already is at war with, or one that is out.
    static bool enemy_next_door(const World& world, Deck deck, int n);
    static bool enemy_beside(const World& world, Deck deck);  // at either end of that deck
    bool would_grow(const World& world, Deck deck) const;     // rich, or that deck is full
    void arm(World& world, Deck deck, int x);                 // a Security Column near that cell

    std::vector<Idea> ideas_;  // one entry a time it will be thought: more often is more urgent
    std::vector<Wish> wishes_;
    std::array<int, 3> crowded_{};  // per deck: how often it has found no room there since the last segment
    LevelRandom dice_;
    LevelRandom war_dice_;  // for war, which leaves the draws of a peaceful mission alone
    std::string race_;
    std::vector<std::string> wanted_;                    // rooms it would build and has no plans of: it buys them
    std::vector<std::string> full_;                      // rooms it found no spot for
    int full_since_ = -1, full_of_ = 0;                  // when, and how many rooms and segments there were then
    int looking_ = 0, best_ = -1, seen_ = 0, rest_ = 0;  // the wishes
    float best_worth_ = 0;
    int hire_from_ = 0;  // the round from which on it may hire again
    int visited_ = 0;    // the round its last trader leaves, so that it deals with each once
};

// The first spot a room fits on that deck, from the near wall on; a room of free size drawn five by five and furnished,
// the door in the near wall and the pieces along the far one. The autopilot builds with it too.
std::optional<RoomPlacement> room_plan(const World& world, const std::string& type, Deck deck = Deck::kSub,
                                       int from_row = 0);

}  // namespace startopia
