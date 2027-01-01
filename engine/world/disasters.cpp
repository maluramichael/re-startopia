// Meteor showers, starquakes and the evacuation of a deck (docs/engine/missions.md, "Events"): the script calls them,
// here they do their damage. They have dice of their own (World::fall_).
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "world/world.h"

namespace startopia {
namespace {

// The exe, 0x411250: a shower keeps three meteors in the air. One starts so far away (256 a cell) along a slanted line,
// comes closer by METEOR_SPEED four times a round and goes off once it is so far below the floor.
constexpr size_t kFalling = 3;
constexpr int kStartDistance = 0xC04, kStartSpread = 0x200, kGoesOff = 0x26B;
// The square around the place it hits: so many cells before it, and the size.
constexpr int kReachBefore = 3, kReach = 6;
constexpr int kCrater = 3, kCraterSpread = 3;  // its radius in cells: 3 to 5
constexpr int kUnits = 256, kHalf = kUnits / 2;

}  // namespace

// The exe, 0x4716F0: whoever is on the same deck of the segment gets a fright as well.
void World::hit(Room& room, double power) {
    if (!room.built() || !room.switched_on || room.wear >= kWearMost) return;
    char name[40];
    std::snprintf(name, sizeof(name), "ROOM_DETERIORATIONS_LASER_%04d", room_number(room.at.type));
    const double wear = room.wear + tuned(name, 0) * power;
    room.wear = wear >= kWearMost ? kWearMost : static_cast<int>(wear);
    frighten(room.at.deck, segment_of(room.at.x), tuned("PEEP_FIGHT_SCARY_HITBY", 20));
}

void World::hit(Scuzzer& s, double power) {
    s.condition =
        std::max(0, s.condition + static_cast<int>(data_.mood("MOOD_HIT_BY_LASER", "scutter").at(kBody) * power));
}

int& World::fright(Deck deck, int segment) {
    return fright_[static_cast<size_t>(deck) * 16 + static_cast<size_t>(segment & 15)];
}

void World::frighten(Deck deck, int segment, int rounds) {
    int& now = fright(deck, segment);
    now = std::max(now, rounds);
}

bool World::scared(Deck deck, int segment) const {
    return fright_[static_cast<size_t>(deck) * 16 + static_cast<size_t>(segment & 15)] > tuned("PEEP_FIGHT_SCARY", 1);
}

// The exe, 0x4FCBA0.
void World::evacuate(Deck deck, int segment, int seconds) {
    if (seconds > 0) frighten(deck, segment, seconds * kRoundsPerSecond);
}

// The exe, 0x4A6880: into the calmer of the neighbouring segments, or to the deck above or below where that one is
// calmer still. Both neighbours are asked for, whether they are the player's or not.
bool World::flee(Peep& p) {
    const int here = segment_of(p.x);
    // Who is at a deed or a fight stays.
    const bool stays = p.job == Peep::Job::kAttack || p.job == Peep::Job::kPlant || p.job == Peep::Job::kSmash ||
                       p.job == Peep::Job::kMuster || p.job == Peep::Job::kThrough;
    if (p.crime < 0 || stays || p.job == Peep::Job::kFlee || p.job == Peep::Job::kLeave || !scared(p.deck, here))
        return false;
    // Down from the upper decks, up from the sub deck.
    const Deck other = p.deck == Deck::kSub ? Deck::kMid : static_cast<Deck>(static_cast<int>(p.deck) - 1);
    const int next = fright(p.deck, here + 1), last = fright(p.deck, here - 1), beside = fright(other, here);
    if (next <= last && ((beside <= next && flee_to(p, other, here)) || flee_to(p, p.deck, here + 1))) return true;
    return (beside <= last && flee_to(p, other, here)) || flee_to(p, p.deck, here - 1);
}

// The exe, 0x4A9C30: to a spot of that segment by chance, over the lift if it is on another deck.
bool World::flee_to(Peep& p, Deck deck, int segment) {
    if (!span(deck).has(segment) || locked(deck)) return false;
    Ways from = ways(p.deck, p.x, p.y);
    if (deck != p.deck) {
        int lift = -1;
        for (const int cell : lift_cells(p.deck, deck))
            if (from.steps[cell] >= 0 && (lift < 0 || from.steps[cell] < from.steps[lift])) lift = cell;
        if (lift < 0) return false;
        from = ways(deck, grid_x(lift), grid_y(lift));
    }
    for (int tries = 0; tries < 20; ++tries) {
        const int x = segment * kSegmentCellsAlong + fall_.next() % kSegmentCellsAlong;
        const int y = fall_.next() % kSegmentCellsAcross;
        const int cell = grid_cell(x, y);
        if (blocked(deck, x, y) || from.steps[static_cast<size_t>(cell)] < 0) continue;
        p.job = Peep::Job::kFlee, p.target = cell, p.place = static_cast<int>(deck), p.since = -1, p.partner = 0;
        p.thieving = false;
        change(p, data_.mood("MOOD_INC_FLEE", p.race));
        return true;
    }
    return false;
}

std::vector<Rock> World::rocks(Deck deck, float into) const {
    const float ahead = into * static_cast<float>(4 * tuned("METEOR_SPEED", 128));
    std::vector<Rock> out;
    for (const Shower& s : showers_) {
        if (s.deck != deck) continue;
        for (const Meteor& m : s.falling) {
            const float far = static_cast<float>(m.distance) - ahead;
            out.push_back(
                {{static_cast<float>(m.x * kUnits + kHalf) + far, static_cast<float>(m.y * kUnits + kHalf) - far, -far},
                 static_cast<uint32_t>(m.x * kSegmentCellsAcross + m.y + 1)});
        }
    }
    return out;
}

void World::meteor_shower(Deck deck, int segment, int quantity) {
    if (span(deck).has(segment) && quantity > 0) showers_.push_back({deck, segment, quantity, {}});
}

// The exe, 0x411F10: of every cell with a room so many in 16 get a blow. Each segment deck has dice of its own.
void World::quake(int strength, std::optional<int> segment, std::optional<Deck> deck) {
    quake_ = {round_, segment, deck};
    for (const Deck d : {Deck::kSub, Deck::kMid, Deck::kBio}) {
        if (deck && d != *deck) continue;
        for (int s = span(d).first; s < span(d).end(); ++s) {
            if (segment && segment_on_ring(s - *segment)) continue;
            LevelRandom dice{static_cast<uint32_t>(((first_segment_ + s) & 15) + static_cast<int>(d) + round_)};
            for (int y = 0; y < kSegmentCellsAcross; ++y)
                for (int x = s * kSegmentCellsAlong; x < (s + 1) * kSegmentCellsAlong; ++x)
                    if (Room* const room = room_on(d, x, y); room && dice.next() % 16 < strength)
                        hit(*room, tuned("BLAST_AMT_QUAKE", 5));
        }
    }
}

Room* World::room_on(Deck deck, int x, int y) {
    return const_cast<Room*>(room_at(deck, x, y));
}

void World::tick_disasters() {
    for (int& f : fright_) f = std::max(0, f - 1);
    const int speed = 4 * tuned("METEOR_SPEED", 128);
    for (Shower& shower : showers_) {
        std::vector<Meteor> falling;
        falling.swap(shower.falling);
        for (Meteor& m : falling) {
            m.distance -= speed;
            // The line goes on below the floor, towards the start of the ring and the far wall.
            const auto cell = [](int units) {
                return static_cast<int>(std::floor(static_cast<double>(units) / kUnits));
            };
            const int along = m.x * kUnits + kHalf + m.distance, across = m.y * kUnits + kHalf - m.distance;
            const int x = cell(along), y = std::clamp(cell(across), 0, kSegmentCellsAcross - 1);
            if (m.distance < -kGoesOff) {
                strike(shower.deck, x, y);
                continue;
            }
            shower.falling.push_back(m);
            // The exe, 0x411250: under the land of the bio deck it digs, again every round until it goes off.
            const auto under = [&](int distance, int a, int b) {
                return static_cast<float>(distance) <
                       ground_height(land_, static_cast<float>(a), static_cast<float>(b));
            };
            if (shower.deck != Deck::kBio || !under(m.distance, along, across)) continue;
            // It comes to the ground once: what that throws up.
            if (!under(m.distance + speed, along + speed, across - speed)) impacts_.push_back({along, across, round_});
            land_.crater(x, y, kCrater + fall_.next() % kCraterSpread);
        }
        while (shower.falling.size() < kFalling && shower.left > 0) {
            --shower.left;
            Meteor m;
            m.x = shower.segment * kSegmentCellsAlong + fall_.next() % kSegmentCellsAlong;
            m.y = fall_.next() % kSegmentCellsAcross;
            m.distance = kStartDistance + fall_.next() % kStartSpread;
            shower.falling.push_back(m);
        }
    }
    showers_.erase(
        std::remove_if(showers_.begin(), showers_.end(), [](const Shower& s) { return !s.left && s.falling.empty(); }),
        showers_.end());
}

// A meteor hits: the full force of a bomb on every cell of the square, so a room gets it once for each of its cells.
void World::strike(Deck deck, int x, int y) {
    const int power = tuned("BLAST_AMT_BOMB", 10);
    x = cell_on_ring(x);
    const int left = x - kReachBefore, top = y - kReachBefore;
    const auto within = [&](Deck d, int cx, int cy) {
        const int in = way_along(left, cx);
        return d == deck && in >= 0 && in < kReach && cy >= top && cy < top + kReach;
    };
    for (int cy = std::max(0, top); cy < std::min(kSegmentCellsAcross, top + kReach); ++cy)
        for (int cx = left; cx < left + kReach; ++cx)
            if (span(deck).has(segment_of(cx)))
                if (Room* const room = room_on(deck, cx, cy)) hit(*room, power);
    for (Peep& p : peeps_)
        if (within(p.deck, p.x, p.y)) hurt(p, power);
    for (Scuzzer& s : scuzzers_)
        if (within(s.deck, s.x, s.y)) hit(s, power);
    // The exe, 0x4063E0 and 0x404D70: what is in a crate is damaged goods afterwards, a bomb goes off a second later.
    for (PortablePlacement& p : portables) {
        if (!within(p.deck, p.x, p.y)) continue;
        if (p.fuse)
            p.fuse = std::min(p.fuse, round_ + kRoundsPerSecond);
        else if (storable(p.type))
            ruin(p), ++revision_;
    }
    // The exe, 0x44E0B0: a tree that is hit is gone at once.
    if (deck == Deck::kBio)
        plants_.erase(std::remove_if(plants_.begin(), plants_.end(),
                                     [&](const Plant& p) {
                                         if (!within(deck, p.x, p.y)) return false;
                                         burnt_.push_back({p.x, p.y, round_});
                                         ++revision_;
                                         return true;
                                     }),
                      plants_.end());
    blasts_.push_back({deck, x, y, round_, true});
}

}  // namespace startopia
