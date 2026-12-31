// The casino: a Roulesse wheel that starts by itself every now and then, and guests who stake the price of a visit on
// red or green, get twice that back or leave in a bad mood. Rules and numbers are those of the original (0x454090 the
// wheel, 0x454C00 a guest).
#include "world/casino.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "world/projection.h"
#include "world/world.h"

namespace startopia {
namespace {

using Spot = std::array<float, 2>;

// The wheel's middle lies half a cell behind that of the room; the places stand on two circles around it (0x453D70).
constexpr float kBehind = 124 / 256.0f, kInner = 364 / 256.0f, kOuter = 576 / 256.0f;
// assumption: the guests walk between the two rings of desks.
constexpr float kGangway = 470 / 256.0f;

constexpr GambleTakes kTakes[] = {
    {"salt_hog", 16, 12, 14, 26},   {"grey", 17, 29, 13, 24},     {"targ", 13, 13, 12, 24},
    {"zedem_monk", 11, 12, 12, 28}, {"siren", 13, 9, 14, 41},     {"male_siren", 1, 5, 13, 20},
    {"gor", 11, 14, 15, 29},        {"karmarama", 9, 17, 15, 16}, {"turakken", 13, 8, 9, 19},
    {"gem_slug", 12, 9, 14, 0},     {kPenitent, 16, 0, 0, 0},
};

// From the room's middle as the model has it, front towards +y, to the deck and back.
Spot placed(const Room& room, Spot at) {
    for (int q = 0; q < (room.at.quarter_turns & 3); ++q) at = {-at[1], at[0]};
    return {room.at.x + room.size.along / 2.0f + at[0], room.at.y + room.size.across / 2.0f + at[1]};
}

Spot unplaced(const Room& room, const Spot& at) {
    Spot out{at[0] - room.at.x - room.size.along / 2.0f, at[1] - room.at.y - room.size.across / 2.0f};
    for (int q = 0; q < (room.at.quarter_turns & 3); ++q) out = {out[1], -out[0]};
    return out;
}

// On a circle around the wheel's middle, 0 at its back.
Spot around(float angle, float distance) {
    return {-std::sin(angle) * distance, -std::cos(angle) * distance - kBehind};
}

float angle_of(int place) {
    constexpr float kEighth = kPi / 4;
    return place < Casino::kInnerPlaces ? static_cast<float>(place) * 2 * kEighth
                                        : (static_cast<float>(place - Casino::kInnerPlaces) + 0.5f) * kEighth;
}

float distance_of(int place) {
    return place < Casino::kInnerPlaces ? kInner : kOuter;
}

float length(const Spot& a, const Spot& b) {
    return std::hypot(b[0] - a[0], b[1] - a[1]);
}

// The corners of a guest's way, seen from the room's middle.
std::vector<Spot> way_of(const Room& room, const Spot& from, int place) {
    constexpr int kSteps = 8;
    // The model's front is nine cells wide or deep, whichever way the room is turned.
    const float front = static_cast<float>(room.at.quarter_turns & 1 ? room.size.along : room.size.across) / 2;
    std::vector<Spot> out{unplaced(room, from), {0, front}};
    const float turn = std::remainder(angle_of(place) - kPi, 2 * kPi);  // from the door on
    for (int i = 0; i <= kSteps; ++i) out.push_back(around(kPi + turn * static_cast<float>(i) / kSteps, kGangway));
    out.push_back(around(angle_of(place), distance_of(place)));
    return out;
}

}  // namespace

const GambleTakes& gamble_takes(const std::string& race) {
    const auto found =
        std::find_if(std::begin(kTakes), std::end(kTakes), [&](const GambleTakes& t) { return race == t.race; });
    return found == std::end(kTakes) ? kTakes[0] : *found;
}

std::array<float, 2> casino_place(const Room& room, int place) {
    return placed(room, around(angle_of(place), distance_of(place)));
}

std::array<float, 2> casino_view(const Room& room, int place) {
    return placed(room, around(angle_of(place), place < Casino::kInnerPlaces ? 0 : 2 * kOuter));
}

float casino_way_length(const Room& room, const std::array<float, 2>& from, int place) {
    const std::vector<Spot> way = way_of(room, from, place);
    float out = 0;
    for (size_t i = 1; i < way.size(); ++i) out += length(way[i - 1], way[i]);
    return out;
}

std::array<float, 2> casino_way(const Room& room, const std::array<float, 2>& from, int place, float done) {
    const std::vector<Spot> way = way_of(room, from, place);
    float left = std::clamp(done, 0.0f, 1.0f) * casino_way_length(room, from, place);
    for (size_t i = 1; i < way.size(); ++i) {
        const float leg = length(way[i - 1], way[i]);
        if (left < leg) {
            const float part = left / leg;
            return placed(room, {way[i - 1][0] + (way[i][0] - way[i - 1][0]) * part,
                                 way[i - 1][1] + (way[i][1] - way[i - 1][1]) * part});
        }
        left -= leg;
    }
    return placed(room, way.back());
}

// Pocket k begins at 0xBFF - angle / 2 + k * 0x80, 2048 per turn, and the ball is at the angle itself.
int Casino::pocket_under_ball() const {
    return ((angle - (0xBFF - (angle >> 1))) & 0x7FF) / (0x800 / kPockets);
}

Casino::Colour Casino::colour() const {
    return colour_of(pocket_under_ball());
}

void World::run_casino(Room& room) {
    Casino& c = room.casino;
    if (!room.built()) return;
    const int house = std::clamp(tuned("CASINO_HOUSE_WIN_COUNT", 1), 0, Casino::kPockets);
    if (!c.dice.state) c.dice.state = static_cast<uint32_t>(room.at.x * 256 + room.at.y + 1), c.house = house;
    c.before = c.angle, c.drift_before = c.drift;
    const auto turn = [&] {
        c.angle = (c.angle + c.speed) & (Casino::kTurn - 1);
        c.drift = std::abs(c.speed);
    };
    if (!room.working()) {
        // It runs down slowly.
        if (c.speed)
            c.speed -= c.speed > 0 ? 1 : -1;
        else
            c.countdown = Casino::kCountFrom;
        turn();
    } else {
        --c.countdown;
        if (c.countdown == 50) c.countdown -= c.dice.next() & 15;
        if (c.countdown == 0) c.result = c.colour();  // it turns once more after that, by a tiny bit
        if (c.countdown == Casino::kShows) c.shown = c.result;
        if (c.countdown == Casino::kClears) c.shown = c.result = Casino::kNone;
        if (c.countdown == Casino::kRestarts) {
            c.countdown = Casino::kCountFrom;
            // The house of a worn wheel has any number of pockets, the more the more it is worn.
            const float worn = static_cast<float>(room.wear) / kWearMost;
            c.house = worn > 0.2f ? c.dice.next() % (static_cast<int>(worn * 10) + 1) : house;
        }
        turn();
        if (c.countdown > 100) c.speed += 4;
        if (c.countdown < 0)
            c.speed = 0;
        else if (c.countdown < 25)
            c.speed -= 4;
    }
}

// A free place, looked for from another one each round on (0x453F90).
void World::enter_casino(Peep& p) {
    p.act = Peep::kStepsUp, p.charge = Casino::kNone, p.stride = 0;
    p.place = free_place(p, static_cast<int>(round_ % Casino::kPlaces), Casino::kPlaces);
}

// To its place, one game after the other as long as it wins, and out again. busy: rounds of the way in, below 0 on the
// way out; stride: rounds of what it does there; charge: the colour it has staked on.
void World::gamble(Peep& p) {
    Room& room = rooms_[static_cast<size_t>(p.target)];
    const int way = std::max(1, walk_in(p));
    const auto turns_to = [&](Peep::AtRoulesse act) { p.act = act, p.stride = 0; };
    const auto leaves = [&](Peep::AtRoulesse act) { turns_to(act), p.charge = Casino::kNone, p.busy = -way; };
    if (p.busy < 0) {
        if (++p.busy < 0) return;
        p.job = Peep::Job::kIdle, p.place = -1;
        // assumption: it tries its luck in the same casino; the original looks for the nearest one again.
        if (p.act == Peep::kTriesAgain && offers(p.target) && (p.resident || p.money >= visit_price(room)))
            p.job = Peep::Job::kGo, p.since = -1;
        return;
    }
    if (p.busy < way) {
        ++p.busy;
        return;
    }
    if (!room.working()) return leaves(Peep::kStepsUp);  // and its stake is gone
    ++p.stride;
    const GambleTakes& takes = gamble_takes(p.race);
    // assumption: a take that its model does not have is as long as the one for standing.
    const auto over = [&](int frames) { return p.stride * kFramesPerRound >= (frames ? frames : takes.stands); };
    switch (p.act) {
        case Peep::kStepsUp:
            if (over(takes.stands)) turns_to(Peep::kPresses);
            return;
        case Peep::kPresses:
            if (!over(takes.presses)) return;
            turns_to(Peep::kBets);
            p.charge = 1 + (room.casino.dice.next() & 1);
            settle(p, room, visit_price(room));  // residents too
            return;
        case Peep::kBets:
            if (room.casino.shown) settle_bet(p, room);
            // Who has had its fun, or whose soul suffers, goes at once.
            if (p.act != Peep::kBets &&
                (p.needs[kFun] >= kNeedMost || p.needs[kSoul] < data_.mood("CUTOFF_BAD_SOUL", p.race)[0]))
                leaves(Peep::kStepsUp);
            return;
        case Peep::kWins:
            if (over(takes.cheers)) turns_to(Peep::kPresses), p.charge = Casino::kNone;
            return;
        default:
            if (over(takes.grumbles)) leaves(room.casino.dice.next() & 7 ? Peep::kTriesAgain : Peep::kStepsUp);
    }
}

// Its stake, or below 0 what it has won; the number comes up over the guest.
void World::settle(Peep& p, const Room& room, int amount) {
    const std::array<float, 2> at = casino_place(room, p.place);
    hand_over(p, amount);
    tag_price(amount, at[0], at[1], room.at.deck);
}

// A faulty wheel lets everybody win. Who loses takes it out on the room.
void World::settle_bet(Peep& p, Room& room) {
    p.stride = 0;
    if (room.faulty || p.charge == room.casino.shown) {
        p.act = Peep::kWins;
        settle(p, room, -2 * visit_price(room));
        change(p, data_.mood("MOOD_INC_GAMBLE_WIN", p.race));
    } else {
        p.act = Peep::kLoses;
        change(p, data_.mood("MOOD_INC_GAMBLE_LOSE", p.race));
        room.wear = std::min(kWearMost, room.wear + tuned("PEEP_CASINO_DAMAGE_LOSE", 100));
    }
}

}  // namespace startopia
