// War between the players of a mission: who is set against whom, the bulkheads that have been broken open and what a
// security scuzzer is to do at a lock (docs/engine/fighting.md, "War"). Players are numbered from 0, the human first;
// the holders' and scripts' numbers are these plus one.
#pragma once
#include <array>

#include "world/mission.h"

namespace startopia {

// The sides of a station: 0 its administrator, 1 to 3 the others.
constexpr int kStationSides = 4;

struct War {
    // The exe's hostility byte: a war is at kFeud and runs out by one every kPeaceRounds, so ten minutes of peace end
    // it (0x4DDC10, Player update 0x4D9EA0).
    static constexpr int kFeud = 100, kPeaceRounds = 36;
    std::array<int, kStationSides * kStationSides> feud{};  // [a * kStationSides + b], the same both ways
    // Bit 16 * deck + n: that deck's bulkhead between the scripts' segments n and n + 1 stands broken open.
    long long breached = 0;
    // The same bits, per player: whose own door there stands unlocked. Each world keeps its own (World::unlocked_),
    // MissionRun hands them round.
    std::array<long long, kStationSides> unlocked{};
    int out = 0;           // bit per player: eliminated
    bool possible = true;  // not DISABLE_WAR

    int at(int a, int b) const { return feud[static_cast<size_t>(a * kStationSides + b)]; }
    void set(int a, int b, int value) {
        feud[static_cast<size_t>(a * kStationSides + b)] = feud[static_cast<size_t>(b * kStationSides + a)] = value;
    }
    bool is_out(int player) const { return out >> player & 1; }
};

// What the button at a bulkhead does (the exe, Segment::DoorState 0x4FAC80).
enum class Lock {
    kBuy,      // nobody holds the segment behind it
    kBreach,   // at war: break it open
    kCapture,  // it is broken open, or its owner is out: take the segment behind it
    kRelock,   // it is broken open: shut it again
    kUnlock,   // a friend behind it: open the own door, at once
    kLock,     // and shut it again
    kCancel    // the order for it
};

// What a security scuzzer is to do at a lock, one at a time (the exe: the player's lock order).
struct LockOrder {
    int segment = 0;  // the one behind the bulkhead, as ours
    Deck deck = Deck::kSub;
    Lock what = Lock::kBreach;
    int worked = 0;  // rounds at the lock
};

}  // namespace startopia
