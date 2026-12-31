// The Roulesse wheel of a casino: sixteen pockets that turn one way, a ball that runs the other way over them, and the
// colour that has won (casino.cpp; the exe: Casino::Update 0x454090). It is part of the room and saved with it.
#pragma once
#include <array>
#include <string>

#include "world/floor.h"  // LevelRandom

namespace startopia {

struct Room;

struct Casino {
    static constexpr int kPlaces = 12, kPockets = 16;
    // The first four places stand around the middle and look at it, the others look out at the wheel.
    static constexpr int kInnerPlaces = 4;
    static constexpr int kTurn = 4096;      // the wheel's angle; the ball goes round twice meanwhile
    static constexpr int kCountFrom = 125;  // rounds from the start of the wheel to its stop, less what is drawn
    // The rounds after the stop, below 0, at which the winner is called out, the guests see it, it is over, and the
    // wheel starts anew.
    static constexpr int kCalls = -5, kShows = -10, kClears = -14, kRestarts = -50;
    enum Colour { kNone, kRed, kGreen, kHouse };

    int angle = 0, before = 0;        // now and a round ago
    int drift = 0, drift_before = 0;  // how far the ball is carried out, likewise
    int speed = 0;                    // of the angle, a round
    int countdown = -1;               // to the stop; below 0 the rounds since
    Colour result = kNone;            // of this game
    Colour shown = kNone;             // the same for the guests, for a few rounds
    int house = 1;                    // so many pockets, from the first on, belong to the house
    LevelRandom dice{0};              // state 0: not started

    // What the pocket under the ball is worth, and its number.
    Colour colour() const;
    int pocket_under_ball() const;
    // The colour of a pocket: the house's, then red and green in turn.
    Colour colour_of(int pocket) const { return pocket < house ? kHouse : pocket & 1 ? kRed : kGreen; }
};

// The frames of a race's takes at the wheel, 0: its model has none.
struct GambleTakes {
    const char* race;
    int stands, presses, cheers, grumbles;
};
const GambleTakes& gamble_takes(const std::string& race);

// Where a guest stands at the wheel, in cells of the deck, and what it looks at there.
std::array<float, 2> casino_place(const Room& room, int place);
std::array<float, 2> casino_view(const Room& room, int place);
// The way of a guest from the cell it stands on: through the door, along the gangway between the desks and up to its
// place. done: 0 to 1.
std::array<float, 2> casino_way(const Room& room, const std::array<float, 2>& from, int place, float done);
float casino_way_length(const Room& room, const std::array<float, 2>& from, int place);

}  // namespace startopia
