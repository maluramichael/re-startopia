// The Plaza Fountain: how high its water stands, and where its guests sit (fountain.cpp; the exe: 0x45A090 the water,
// 0x45A290 a visit). The water is part of the room and saved with it.
#pragma once
#include <array>
#include <string>

namespace startopia {

struct Room;

struct Fountain {
    static constexpr int kPlaces = 8;
    static constexpr int kFull = 248, kRise = 8;  // a round

    int level = 0, before = 0;  // of the water, now and a round ago

    // A round: it rises while the room works and falls when not.
    void step(bool works);
};

// The frames of a race's takes on the bench, 0: its model has none.
struct BenchTakes {
    const char* race;
    int sits_down, sits, gets_up;
};
const BenchTakes& bench_takes(const std::string& race);

// Where a guest sits, in cells of the deck, and what it looks at there.
std::array<float, 2> fountain_place(const Room& room, int place);
std::array<float, 2> fountain_view(const Room& room, int place);
// The way of a guest from the cell it stands on: along the edge of the room, between a basin and the end of a bench,
// and to its place. done: 0 to 1.
std::array<float, 2> fountain_way(const Room& room, const std::array<float, 2>& from, int place, float done);
float fountain_way_length(const Room& room, const std::array<float, 2>& from, int place);

}  // namespace startopia
