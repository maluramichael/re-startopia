// The Plaza Fountain: four jets that rise while there is power, and guests who sit down on the benches between them
// for a while, for nothing. Rules and numbers are those of the original (0x459BE0 the places, 0x45A090 the water,
// 0x45A290 a visit).
#include "world/fountain.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "world/casino.h"
#include "world/room_way.h"
#include "world/world.h"

namespace startopia {
namespace {

// A place lies so far from the middle of the room along the axis its guest looks along, and so far aside.
constexpr float kAhead = 589 / 256.0f, kAside = 410 / 256.0f;
// assumption: guests walk along the edge of the room and go in where a bench ends.
constexpr float kEdge = 973 / 256.0f, kGateAhead = 740 / 256.0f, kGateAside = 260 / 256.0f;
constexpr int kSitsRounds = 97;  // after the first cycle of the take, which is then played to its end

constexpr BenchTakes kTakes[] = {
    {"salt_hog", 11, 10, 10}, {"grey", 12, 9, 10},        {"targ", 19, 8, 14},  {"zedem_monk", 10, 13, 8},
    {"siren", 21, 17, 11},    {"male_siren", 15, 12, 14}, {"gor", 12, 13, 12},  {"karmarama", 11, 14, 10},
    {"turakken", 10, 11, 7},  {"gem_slug", 0, 0, 0},      {kPenitent, 0, 0, 0},
};

// Two to each quarter of the room: the even ones look along x, the odd ones along y, all towards the middle.
Spot at_place(int place, float ahead, float aside) {
    const bool along = place % 2 == 0;
    const float x = place & 2 ? 1.0f : -1.0f, y = place & 4 ? 1.0f : -1.0f;
    return along ? Spot{x * ahead, y * aside} : Spot{x * aside, y * ahead};
}

// The edge the guests walk along is a square; its corners are the even numbers from 0 to 8, which is 0 again.
constexpr float kRound = 8;

Spot edge_point(float at) {
    const int side = static_cast<int>(std::floor(at / 2));
    Spot out{(at - static_cast<float>(2 * side) - 1) * kEdge, -kEdge};
    for (int q = 0; q < (side & 3); ++q) out = {-out[1], out[0]};
    return out;
}

// The number of the edge's point that is nearest to one outside of it.
float edge_number(Spot p) {
    int side = 0;
    while (side < 3 && -p[1] < std::abs(p[0])) p = {p[1], -p[0]}, ++side;
    return static_cast<float>(2 * side + 1) + std::clamp(p[0] / kEdge, -1.0f, 1.0f);
}

// The corners of a guest's way, seen from the room's middle.
std::vector<Spot> way_of(const Room& room, const Spot& from, int place) {
    const Spot start = in_room(room, from), turns_in = at_place(place, kEdge, kGateAside);
    const float first = edge_number(start), round = std::remainder(edge_number(turns_in) - first, kRound);
    std::vector<Spot> out{start, edge_point(first)};
    const float last = first + round;
    if (round > 0)
        for (int side = static_cast<int>(std::floor(first / 2)) + 1; static_cast<float>(2 * side) < last; ++side)
            out.push_back(edge_point(static_cast<float>(2 * side)));
    else
        for (int side = static_cast<int>(std::ceil(first / 2)) - 1; static_cast<float>(2 * side) > last; --side)
            out.push_back(edge_point(static_cast<float>(2 * side)));
    out.push_back(turns_in);
    out.push_back(at_place(place, kGateAhead, kGateAside));
    out.push_back(at_place(place, kAhead, kAside));
    return out;
}

}  // namespace

void Fountain::step(bool works) {
    before = level;
    level = std::clamp(level + (works ? kRise : -kRise), 0, kFull);
}

const BenchTakes& bench_takes(const std::string& race) {
    const auto found =
        std::find_if(std::begin(kTakes), std::end(kTakes), [&](const BenchTakes& t) { return race == t.race; });
    return found == std::end(kTakes) ? kTakes[0] : *found;
}

std::array<float, 2> fountain_place(const Room& room, int place) {
    return on_deck(room, at_place(place, kAhead, kAside));
}

std::array<float, 2> fountain_view(const Room& room, int place) {
    return on_deck(room, at_place(place, 0, kAside));
}

float fountain_way_length(const Room& room, const std::array<float, 2>& from, int place) {
    return way_length(way_of(room, from, place));
}

std::array<float, 2> fountain_way(const Room& room, const std::array<float, 2>& from, int place, float done) {
    return on_deck(room, way_point(way_of(room, from, place), done));
}

// A free place, looked for from a random one on (0x45A0D0).
void World::enter_fountain(Peep& p) {
    p.act = Peep::kArrives, p.stride = 0;
    p.place = free_place(p, dice_.next() % Fountain::kPlaces, Fountain::kPlaces);
}

// To its place, onto the bench, up again and out. busy: rounds of the way in, below 0 on the way out; stride: rounds
// of what it does there. Whether there is water does not matter to who sits already.
void World::enjoy_fountain(Peep& p) {
    const int way = std::max(1, walk_in(p));
    if (p.busy < 0) {
        if (++p.busy == 0) p.job = Peep::Job::kIdle, p.place = -1;
        return;
    }
    if (p.busy < way) {
        ++p.busy;
        return;
    }
    const BenchTakes& takes = bench_takes(p.race);
    const int stands = gamble_takes(p.race).stands;
    // assumption: whose model cannot sit stands there for as long.
    const int cycle = takes.sits ? takes.sits : stands;
    int frames = stands;
    if (p.act == Peep::kSitsDown) frames = takes.sits_down;
    if (p.act == Peep::kSits) frames = cycle * (1 + (kSitsRounds * kFramesPerRound + cycle - 1) / cycle);
    if (p.act == Peep::kGetsUp) frames = takes.gets_up;
    if (++p.stride * kFramesPerRound < frames) return;
    p.stride = 0;
    if (p.act != Peep::kLingers) {
        ++p.act;
        return;
    }
    // Once, and nobody pays.
    change(p, data_.mood("MOOD_INC_FOUNTAIN", p.race));
    p.busy = -way;
}

}  // namespace startopia
