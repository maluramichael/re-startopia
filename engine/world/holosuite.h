// What a HoloSuite is doing: its door, its show and the pictures that float in it (holosuite.cpp; the exe:
// HoloSuite::Update 0x45E7B0). It is part of the room and saved with it.
#pragma once
#include <array>

#include "world/floor.h"  // LevelRandom

namespace startopia {

// One of the pictures that circle the guest during the show.
struct HoloScreen {
    int angle = 0, drift = 0;  // 2048 per turn, and by how much it goes on each round
    int life = 0;              // rounds left, 0: there is none
    bool high = false;         // in the upper of the two bands
};

struct HoloShow {
    enum State {
        kFree,
        kOpens,     // for the guest before it
        kStarts,    // shuts the door, then the light builds up
        kRuns,      // the show
        kEnds,      // opens and waits for the guest to leave
        kShuts,     // behind the guest
        kBreaksOff  // it has lost its power: opens, and nobody pays
    };
    static constexpr int kStates = 7;
    static constexpr int kDoorOpen = 10;  // of door
    static constexpr int kStartRounds = 80, kRunRounds = 60, kEndRounds = 20;
    static constexpr int kScreenRounds = 12;  // how long a screen lives
    State state = kFree;
    int timer = 0;                 // rounds left of kStarts, kRuns and kEnds
    int door = 0, door_moved = 0;  // 0 shut to kDoorOpen, and what the last round moved it
    int film = 0;                  // what kRuns shows, for its sound: holo_film()
    std::array<HoloScreen, 10> screens;
    LevelRandom dice{0};  // state 0: not started
    bool shut() const { return door == 0; }
    // The light that builds up only starts once the door is shut.
    bool glows() const { return (state == kStarts && shut()) || state == kRuns || state == kEnds; }
};

// The sound of a film, a file name in sfx/facilities/holosuite.
constexpr int kHoloFilms = 9;
const char* holo_film(int film);

}  // namespace startopia
