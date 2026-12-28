// What moves in a disco and keeps its time (disco.cpp; the exe: Disco::Update 0x457140, Disco::DjSweep 0x456400).
// It is part of the room and saved with it.
#pragma once
#include <array>

#include "world/floor.h"  // LevelRandom

namespace startopia {

// The DJ or one of its lights, wandering through the room.
struct DiscoBot {
    std::array<float, 3> at{}, before{};     // grid units along and across, and up from the floor
    std::array<float, 3> speed{}, wanted{};  // a round
    int heading = 0, turn = 0;               // 2048 per turn
    int turns = 1, drifts = 1;               // rounds until it draws its turn or its speed anew
};

struct DiscoShow {
    static constexpr int kBots = 4;  // the DJ, then its three lights
    std::array<DiscoBot, kBots> bots;
    LevelRandom dice{0};  // state 0: not started
    float beat = 0;       // of the running one, 0 to 1
    float tempo = 0;      // beats a round
    int track = 0;        // rounds the record still runs
    bool fresh = false;   // a new one has started in this round
    int take = -1;        // what the DJ does: 0 to 3 idle0 to idle3, else it stands
    float pitch = 1;      // of a worn disco, 1: as it should
    bool rising = false;  // the pitch is on its way up
};

}  // namespace startopia
