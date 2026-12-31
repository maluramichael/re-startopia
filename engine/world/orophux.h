// What an Orophux is doing: a grown creature in the middle of its room that picks its guests up, tosses about with them
// and puts them down again (orophux.cpp; the exe: Orophux::Update 0x465580). It is part of the room and saved with it.
#pragma once
#include <array>
#include <vector>

#include "world/floor.h"  // LevelRandom

namespace startopia {

struct Room;

struct Orophux {
    static constexpr int kPlaces = 8;
    // The first seven are what it does, the others lead from one of these to the next.
    enum Take {
        kStands,
        kRests,
        kPicksUp,
        kPutsDown,
        kUndulates,
        kUndulates2,
        kUndulates3,
        kWakes,
        kSettles,
        kToUndulate,
        kToUndulate2,
        kFromUndulate2,
        kToUndulate3,
        kFromUndulate3,
        kTakes
    };
    // The guest at a place wants to be picked up, or put down.
    struct Wish {
        int place = 0;
        bool up = false;
    };
    float growth = 0;     // 0 to 1, it serves nobody before it is grown
    Take take = kStands;  // and what follows on it: the same, unless it leads there
    Take then = kStands;
    float progress = 0;  // 0 to 1 through take
    // Where it was a round ago: below 0 it still had to end the take before, with 1 more through it.
    Take last = kStands;
    float before = 0;
    std::vector<Wish> wishes;
    // A worn one sways: how far it leans and in which direction, in radians, and both a round ago.
    float lean = 0, lean_before = 0, circling = 0, circled = 0;
    LevelRandom dice{0};  // state 0: not started
    // For the sound only and not saved: the rounds of the last guest it took and let go, and the loop of its tossing,
    // 1 to 3, with its volume.
    int took = -1000, let_go = -1000, loop = 0;
    float volume = 0;

    bool grown() const { return growth >= 1; }
    bool undulates() const { return take == kUndulates || take == kUndulates2 || take == kUndulates3; }
    // The wish is put at the end of the queue if it is not in it. True: it is being granted, half of the take is over.
    bool ask(int place, bool up);
    // 2048 per turn, from how the room is turned: towards the guest it serves next.
    int turn() const { return wishes.empty() ? 0 : -(512 + 256 * wishes.front().place); }
};

// A take's name in the model and its frames there.
struct OrophuxTake {
    const char* name;
    int frames;
};
const OrophuxTake& orophux_take(int take);
// How much of a take passes in a round.
float orophux_pace(int take);

// The way of a guest from the cell it stands on, in cells of the deck: straight to the circle its places lie on, then
// along that to its own. done: 0 to 1.
std::array<float, 2> orophux_way(const Room& room, const std::array<float, 2>& from, int place, float done);
float orophux_way_length(const Room& room, const std::array<float, 2>& from, int place);

}  // namespace startopia
