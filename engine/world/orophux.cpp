// The Orophux: grown when its room is built, it picks up the guests who stand around it, tosses about with them on
// board and puts them down again, one after the other. Rules and numbers are those of the original (0x465580 the
// creature, 0x466180 a visit).
#include "world/orophux.h"

#include <algorithm>
#include <cmath>

#include "world/projection.h"
#include "world/world.h"

namespace startopia {
namespace {

constexpr float kReach = 3;  // of its places from the middle, in cells (0x4652E0)
constexpr int kFramesPerRound = 30 / World::kRoundsPerSecond;
constexpr float kFade = 0.1f;  // of the sound, a round
constexpr OrophuxTake kTakeList[Orophux::kTakes] = {{"stand", 16},           {"off", 23},
                                                    {"pickupperson", 28},    {"putdownperson", 22},
                                                    {"undulate", 15},        {"undulate2", 12},
                                                    {"undulate3", 36},       {"offtostand", 10},
                                                    {"standtooff", 13},      {"toundulate", 3},
                                                    {"standtoundulate2", 5}, {"undulate2tostand", 5},
                                                    {"standtoundulate3", 5}, {"undulate3tostand", 4}};

float around(float angle) {
    return std::remainder(angle, 2 * kPi);
}

// From the middle of the room: the angle and distance a guest starts at, and how far round it has to go.
struct Way {
    float angle, distance, round;
    float in() const { return std::abs(distance - kReach); }
    float length() const { return in() + std::abs(round) * kReach; }
};

Way way_of(const Room& room, const std::array<float, 2>& from, int place) {
    const float x = from[0] - room.at.x - room.size.along / 2.0f, y = from[1] - room.at.y - room.size.across / 2.0f;
    const float angle = std::atan2(x, y);
    const float to = (static_cast<float>(place) / 4 - static_cast<float>(room.at.quarter_turns & 3) / 2) * kPi;
    return {angle, std::hypot(x, y), around(to - angle)};
}

void begin(Orophux& o, Orophux::Take what, Orophux::Take through) {
    o.take = through, o.then = what;
}

// What it does when a take has run out. aboard: it carries somebody.
void next_take(Orophux& o, bool aboard) {
    using Take = Orophux::Take;
    if (o.take != o.then) {
        o.take = o.then;
        return;
    }
    switch (o.take) {
        case Take::kRests:
            if (!o.wishes.empty()) begin(o, Take::kStands, Take::kWakes);
            return;
        case Take::kUndulates:  // the model has a take back from this one, but its name is misspelt
            if (!o.wishes.empty()) begin(o, Take::kStands, Take::kStands);
            return;
        case Take::kUndulates2:
            if (!o.wishes.empty()) begin(o, Take::kStands, Take::kFromUndulate2);
            return;
        case Take::kUndulates3:
            if (!o.wishes.empty()) begin(o, Take::kStands, Take::kFromUndulate3);
            return;
        case Take::kPicksUp:
        case Take::kPutsDown:
            if (!o.wishes.empty()) o.wishes.erase(o.wishes.begin());
            break;
        default:
            break;
    }
    if (!o.wishes.empty()) {
        const Take serves = o.wishes.front().up ? Take::kPicksUp : Take::kPutsDown;
        begin(o, serves, serves);
    } else if (!aboard) {
        begin(o, Take::kRests, Take::kSettles);
    } else {
        const int drawn = o.dice.next() % 3;
        if (drawn == 0) begin(o, Take::kUndulates, Take::kToUndulate);
        if (drawn == 1) begin(o, Take::kUndulates2, Take::kToUndulate2);
        if (drawn == 2) begin(o, Take::kUndulates3, Take::kToUndulate3);
    }
}

}  // namespace

const OrophuxTake& orophux_take(int take) {
    return kTakeList[take];
}

float orophux_pace(int take) {
    return static_cast<float>(kFramesPerRound) / static_cast<float>(kTakeList[take].frames);
}

float orophux_way_length(const Room& room, const std::array<float, 2>& from, int place) {
    return way_of(room, from, place).length();
}

std::array<float, 2> orophux_way(const Room& room, const std::array<float, 2>& from, int place, float done) {
    const Way way = way_of(room, from, place);
    const float gone = std::clamp(done, 0.0f, 1.0f) * way.length();
    float angle = way.angle, distance = way.distance;
    if (gone < way.in()) {
        distance += distance < kReach ? gone : -gone;
    } else {
        distance = kReach;
        angle += std::copysign((gone - way.in()) / kReach, way.round);
    }
    return {room.at.x + room.size.along / 2.0f + std::sin(angle) * distance,
            room.at.y + room.size.across / 2.0f + std::cos(angle) * distance};
}

bool Orophux::ask(int place, bool up) {
    const auto mine = [&](const Wish& w) { return w.place == place && w.up == up; };
    if (std::none_of(wishes.begin(), wishes.end(), mine) && wishes.size() < kPlaces) wishes.push_back({place, up});
    return !wishes.empty() && mine(wishes.front()) && take == (up ? kPicksUp : kPutsDown) && progress > 0.5f;
}

// The exe: 0x465580 what it does, 0x484C90 the takes between.
void World::run_orophux(size_t index) {
    Room& room = rooms_[index];
    Orophux& o = room.orophux;
    if (!room.built()) return;
    if (!o.dice.state) o.dice.state = static_cast<uint32_t>(room.at.x * 256 + room.at.y + 1);
    if (!o.grown()) {
        o.growth = std::min(1.0f, o.growth + tuned_real("OROPHUX_GROW_RATE", 0.01f));
        return;
    }
    bool aboard = false;
    std::array<bool, Orophux::kPlaces> present{};
    for (const Peep& p : peeps_)
        if (p.job == Peep::Job::kUse && p.target == static_cast<int>(index) && p.place >= 0) {
            present[static_cast<size_t>(p.place)] = true;
            aboard |= p.act != Peep::kWaitsBelow;
        }
    // assumption: whoever was beamed away, arrested or frightened off is forgotten; the one it reaches for just now
    // goes with the take.
    const bool serves = o.take == Orophux::kPicksUp || o.take == Orophux::kPutsDown;
    if (o.wishes.size() > (serves ? 1u : 0u))
        o.wishes.erase(std::remove_if(o.wishes.begin() + (serves ? 1 : 0), o.wishes.end(),
                                      [&](const Orophux::Wish& w) { return !present[static_cast<size_t>(w.place)]; }),
                       o.wishes.end());
    o.before = o.progress;
    o.progress += orophux_pace(o.take);
    if (o.progress >= 1) {
        o.progress = std::fmod(o.progress, 1.0f);
        o.before -= 1, o.last = o.take;
        next_take(o, aboard);
    }
    if (o.undulates()) {
        if (o.volume <= 0) o.loop = 1 + o.take - Orophux::kUndulates;
        o.volume = std::min(1.0f, o.volume + kFade);
    } else {
        o.volume = std::max(0.0f, o.volume - kFade);
    }
    sway(room);
}

// Also 0x465580: a worn one leans and circles, the faster and the further the more it is worn.
void World::sway(Room& room) const {
    Orophux& o = room.orophux;
    o.lean_before = o.lean, o.circled = o.circling;
    o.lean = 0;
    const int from = tuned("OROPHUX_DAMAGE_DISPLAY", 10000);
    if (room.wear <= from || from >= kWearMost) return;
    const float worn = static_cast<float>(room.wear - from) / static_cast<float>(kWearMost - from);
    const float slow = tuned_real("OROPHUX_DAMAGE_MIN_FREQ", 0.01f), fast = tuned_real("OROPHUX_DAMAGE_MAX_FREQ", 0.4f);
    o.circling += slow + (fast - slow) * worn;
    if (o.circling >= 2 * kPi) o.circling -= 2 * kPi, o.circled -= 2 * kPi;
    // It holds still while it reaches for somebody.
    float share = 1;
    if (o.take == Orophux::kPicksUp || o.take == Orophux::kPutsDown)
        share = 5 * std::max({0.0f, 0.2f - o.progress, o.progress - 0.8f});
    o.lean = tuned_real("OROPHUX_DAMAGE_MAX_AMP", 0.5f) * worn * share;
}

// A free place, looked for from another one each round on (0x465390).
void World::enter_orophux(Peep& p) {
    p.act = Peep::kWaitsBelow;
    for (int i = 0; i < Orophux::kPlaces; ++i) {
        p.place = static_cast<int>((round_ + i) % Orophux::kPlaces);
        if (std::none_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                return o.number != p.number && o.job == Peep::Job::kUse && o.target == p.target && o.place == p.place;
            }))
            return;
    }
}

// To its place, up, around, down and out again. busy: rounds of the way in, below 0 on the way out.
void World::ride_orophux(Peep& p) {
    Room& room = rooms_[static_cast<size_t>(p.target)];
    Orophux& o = room.orophux;
    const int way = std::max(1, walk_in(p));
    if (p.busy < 0) {
        if (++p.busy == 0) p.job = Peep::Job::kIdle, p.place = -1;
        return;
    }
    if (p.busy < way) {
        ++p.busy;
        return;
    }
    if (p.act == Peep::kWaitsBelow) {
        // assumption: without power nobody waits any longer; the original's creature does not ask for power, so it
        // still puts down whom it has.
        if (!room.working()) {
            p.busy = -way;
        } else if (o.ask(p.place, true)) {
            p.act = Peep::kAboard;
            o.took = round_;
        }
    } else if (p.act == Peep::kAboard) {
        if (!o.undulates()) return;
        change(p, worn_mood("MOOD_INC_OROPHUXING", room, p.race));
        p.act = Peep::kHasRidden;
    } else if (o.ask(p.place, false)) {
        p.act = Peep::kWaitsBelow;
        o.let_go = round_;
        if (!p.resident) pay(p, room, visit_price(room));
        p.busy = -way;
    }
}

}  // namespace startopia
