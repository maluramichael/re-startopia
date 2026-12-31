// The Rough, Cocktail and Beer Bar and the Slugpartment: a counter and tables with their seats, where a guest stays
// until something else is more urgent (the exe's goal 0x450E00, docs/mechanik.md, "Bars").
#include <algorithm>
#include <cmath>
#include <vector>

#include "core/random.h"
#include "world/world.h"

namespace startopia {
namespace {

// The seats of a piece, in cells from the point its model turns about, before it is turned (the exe, 0x450050,
// 0x4517B0 and 0x450290). centre: where that point lies from the middle of the piece's own cell, both ways.
struct BarPiece {
    const char* type;
    bool table;
    float centre;
    float seats[4][2];
    int count = 4;  // of its seats
};
constexpr BarPiece kBarPieces[] = {
    {"rough_bar_bar", false, -0.5f, {{0.78f, 1.5f}, {0.39f, 1.5f}, {-0.39f, 1.5f}, {-0.78f, 1.5f}}},
    {"beer_bar_bar", false, 0, {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}},
    {"cocktail_bar_bar", false, 0, {{2, 0}, {0, 2}, {-2, 0}, {0, -2}}},
    {"rough_bar_table", true, 0, {{0, -0.39f}, {0.39f, 0}, {0, 0.39f}, {-0.39f, 0}}},
    {"beer_bar_table", true, 0, {{-0.31f, -0.31f}, {0.31f, -0.31f}, {0.31f, 0.31f}, {-0.31f, 0.31f}}},
    {"cocktail_bar_table", true, 0, {{0, -0.39f}, {0.39f, 0}, {0, 0.39f}, {-0.39f, 0}}},
    {"slug_bar_bar", false, 0, {{1, 1}, {-1, 1}, {-1, -1}, {1, -1}}},
    {"slug_bar_table", true, 0, {{0, 0}}, 1}};  // the pod, a slug lies in the middle of it

// Where the steam leaves a counter, from the point its model turns about, before it is turned: x and y in cells, the
// height in model units (the exe, 0x44F0A0). It looks for the rough and the beer bar's counter only.
struct Tap {
    const char* type;
    float x, y, height;
};
constexpr Tap kTaps[] = {{"rough_bar_bar", -152 / 256.0f, -24 / 256.0f, 748}, {"beer_bar_bar", -100 / 256.0f, 0, 496}};

// The droid flies from one place of its room to the next in so many rounds (the exe, 0x450520: PIANOBOT_SPEED times
// ten a round).
constexpr int kFlight = 100;

// Where its flight number n ends, and how it is turned there: anywhere in the room, up to 45 degrees or so either way
// (the exe, 0x4503A0). assumption: the original draws this from its common dice; a picture must not use ours.
Pianist flight_end(const Room& room, int n) {
    const float along = static_cast<float>(room.size.along), across = static_cast<float>(room.size.across);
    Pianist out{{room.at.x + along / 2, room.at.y + across / 2}, room.at.quarter_turns * 512};
    if (n <= 0) return out;  // it starts in the middle
    Random random{static_cast<uint32_t>(n) * 2654435761u + static_cast<uint32_t>(room.at.x * 64 + room.at.y)};
    out.at[0] += static_cast<float>(random.next(1023) - 512) / 1024 * along;
    out.at[1] += static_cast<float>(random.next(1023) - 512) / 1024 * across;
    out.heading += random.next(511) - 255;
    return out;
}

// A need below this ends the visit (the exe, 0x450CC0); the mind and fun do not count.
constexpr int kUrgent = 3000;
constexpr Need kPressing[] = {kBody, kSoul, kLove, kNourishment, kSleep, kToilet};
// With more drink than this somebody at a table passes out, and wakes again below the second (0x450E00).
constexpr int kPassesOut = 1000, kWakes = 500;
// assumption: what it does at its seat lasts so long; the original decides when a take has played.
constexpr int kSip = 12;
// One chance in so many after each sip to get a drink at the counter, or to sit down with it.
constexpr int kMoves = 32;

const BarPiece* bar_piece(const std::string& type) {
    for (const BarPiece& piece : kBarPieces)
        if (type == piece.type) return &piece;
    return nullptr;
}

std::array<float, 2> turned(float x, float y, int quarter_turns) {
    for (int q = 0; q < (quarter_turns & 3); ++q) {
        const float was = x;
        x = -y, y = was;
    }
    return {x, y};
}

// The piece a peep sits at, nullptr: it is gone.
const Fitting* seat_piece(const Room& room, const Peep& p) {
    if (p.place < 0 || p.place >= static_cast<int>(room.at.fittings.size())) return nullptr;
    const Fitting& piece = room.at.fittings[static_cast<size_t>(p.place)];
    return bar_piece(piece.type) ? &piece : nullptr;
}

}  // namespace

std::array<float, 2> bar_point(const Fitting& piece) {
    const BarPiece* bar = bar_piece(piece.type);
    const float centre = bar ? bar->centre : 0;
    const std::array<float, 2> at = turned(centre, centre, piece.quarter_turns);
    return {piece.x + 0.5f + at[0], piece.y + 0.5f + at[1]};
}

bool bar_table(const std::string& type) {
    const BarPiece* piece = bar_piece(type);
    return piece && piece->table;
}

bool bar_pod(const std::string& type) {
    const BarPiece* piece = bar_piece(type);
    return piece && piece->count == 1;
}

bool in_a_hurry(const Peep& p) {
    return std::any_of(std::begin(kPressing), std::end(kPressing), [&](Need n) { return p.needs[n] < kUrgent; });
}

int bar_seats(const Room& room) {
    int seats = 0;
    for (const Fitting& f : room.at.fittings)
        if (const BarPiece* piece = bar_piece(f.type)) seats += piece->count;
    return seats;
}

void tell_pianist(Room& room, int round) {
    if (room.working() != room.playing) room.playing = !room.playing, room.switched = round;
    room.played += room.playing;
}

Pianist pianist(const Room& room, float fraction) {
    const float flown = static_cast<float>(room.played) + (room.playing ? fraction : 0);
    const int n = static_cast<int>(flown) / kFlight;
    // Slow off and slow in.
    const float way = (1 - std::cos((flown / kFlight - static_cast<float>(n)) * 3.14159265f)) / 2;
    const Pianist from = flight_end(room, n), to = flight_end(room, n + 1);
    return {{from.at[0] + (to.at[0] - from.at[0]) * way, from.at[1] + (to.at[1] - from.at[1]) * way},
            from.heading + static_cast<int>(std::lround(static_cast<float>(to.heading - from.heading) * way))};
}

std::optional<Vec3> counter_steam(const Room& room) {
    if (!room.working()) return std::nullopt;
    for (const Fitting& piece : room.at.fittings)
        for (const Tap& tap : kTaps) {
            if (piece.type != tap.type) continue;
            const std::array<float, 2> from = turned(tap.x, tap.y, piece.quarter_turns), centre = bar_point(piece);
            return Vec3{centre[0] + from[0], centre[1] + from[1], tap.height};
        }
    return std::nullopt;
}

std::array<float, 2> World::bar_position(const Peep& p) const {
    const Fitting* piece = seat_piece(rooms_[static_cast<size_t>(p.target)], p);
    if (!piece || p.act == Peep::kBarLeaves) return {p.x + 0.5f, p.y + 0.5f};
    const BarPiece& bar = *bar_piece(piece->type);
    const float* seat = bar.seats[std::clamp(p.charge, 0, bar.count - 1)];
    const std::array<float, 2> from = turned(seat[0], seat[1], piece->quarter_turns), centre = bar_point(*piece);
    return {centre[0] + from[0], centre[1] + from[1]};
}

// spot: where the walk to the seat, or out again, has started, in 256ths of a cell.
std::array<float, 2> walk_start(const Peep& p) {
    return {p.spot[0] / 256.0f, p.spot[1] / 256.0f};
}

// From where it stands now.
void World::set_off(Peep& p) {
    const std::array<float, 2> at = bar_position(p);
    p.spot = {static_cast<int>(std::lround(at[0] * 256)), static_cast<int>(std::lround(at[1] * 256)), 0, 0};
    p.busy = 0, p.stride = 0;
}

// Any free seat, at a table only, or at a counter only.
bool World::take_seat(Peep& p, Seat wanted) {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    std::vector<std::array<int, 2>> free;
    for (int i = 0; i < static_cast<int>(room.at.fittings.size()); ++i) {
        const BarPiece* piece = bar_piece(room.at.fittings[static_cast<size_t>(i)].type);
        if (!piece || (wanted != Seat::kAny && piece->table != (wanted == Seat::kTable))) continue;
        for (int seat = 0; seat < piece->count; ++seat)
            if (std::none_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                    return o.number != p.number && o.job == Peep::Job::kUse && o.target == p.target && o.place == i &&
                           o.charge == seat && o.act != Peep::kBarLeaves;
                }))
                free.push_back({i, seat});
    }
    if (free.empty()) return false;
    const std::array<int, 2>& drawn = free[dice_.next() % free.size()];
    p.place = drawn[0], p.charge = drawn[1], p.act = Peep::kBarSits;
    return true;
}

// Through the door to a seat.
void World::enter_bar(Peep& p) {
    p.spot = {p.x * 256 + 128, p.y * 256 + 128, 0, 0};
    p.stride = 0;
    if (!take_seat(p, Seat::kAny)) p.job = Peep::Job::kIdle;
}

// A visitor pays when it goes (0x426810), and walks to the door.
void World::leave_bar(Peep& p) {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    if (!p.resident) pay(p, room, visit_price(room));
    set_off(p);
    p.act = Peep::kBarLeaves;
}

bool World::seated(const Peep& p) const {
    return p.act != Peep::kBarLeaves && p.busy > walk_in(p);
}

void World::drink(Peep& p) {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    const Fitting* piece = seat_piece(room, p);
    ++p.busy;
    if (p.act == Peep::kBarLeaves) {
        if (p.busy > walk_in(p)) p.job = Peep::Job::kIdle, p.place = -1, p.act = Peep::kVisits;
        return;
    }
    if (!piece || !room.working()) return leave_bar(p);
    if (p.busy <= walk_in(p)) return;  // on its way to the seat
    if (p.act == Peep::kBarAsleep) {
        if (p.needs[kDrunkness] < kWakes) p.act = Peep::kBarSits, p.stride = 0;
        return;
    }
    if (++p.stride < kSip) return;
    p.stride = 0;
    if (in_a_hurry(p)) return leave_bar(p);
    const bool table = bar_table(piece->type);
    if (dice_.next() % kMoves == 0) {
        set_off(p);
        if (take_seat(p, table ? Seat::kCounter : Seat::kTable)) return;
        p.busy = walk_in(p);  // none free: it stays where it is
    }
    if (table && p.needs[kDrunkness] > kPassesOut) {
        p.act = Peep::kBarAsleep;
        return;
    }
    // At a table it drinks, talks to the left or to the right, or just sits; at the counter it orders or drinks.
    const int drawn = static_cast<int>(dice_.next() % (table ? 4 : 3));
    if (table) {
        const bool alone = drawn == 3 || bar_pod(piece->type);
        p.act = drawn == 0 ? Peep::kBarDrinks : alone ? Peep::kBarSits : Peep::kBarTalks;
        if (drawn == 0) change(p, data_.mood("MOOD_INC_BOOZING", p.race));
    } else {
        p.act = drawn == 0 ? Peep::kBarDrinks : drawn == 1 ? Peep::kBarOrders : Peep::kBarSits;
    }
}

}  // namespace startopia
