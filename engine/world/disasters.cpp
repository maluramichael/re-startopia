// Meteor showers, starquakes and the evacuation of a deck (docs/architecture.md, "Events"): the script calls them, here
// they do their damage. They have dice of their own (World::fall_).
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
constexpr int kUnits = 256;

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

// The exe, 0x4A6880: into the calmer of the neighbouring segments, to a spot by chance.
// ponytail: the original also flees to the deck above or below; nobody changes the deck here yet.
bool World::flee(Peep& p) {
    const int here = segment_of(p.x);
    // Who is at a deed or a fight stays, and so do the residents of the four fighting races (the exe, 0x4A6840).
    const bool stays =
        p.job == Peep::Job::kAttack || p.job == Peep::Job::kPlant ||
        (p.resident && (p.race == "salt_hog" || p.race == "grey" || p.race == "gor" || p.race == "targ"));
    if (p.crime < 0 || stays || p.job == Peep::Job::kFlee || p.job == Peep::Job::kLeave || !scared(p.deck, here))
        return false;
    int to = 0;
    bool found = false;
    for (const int next : {here + 1, here - 1})
        if (span_.has(next) && (!found || fright(p.deck, next) < fright(p.deck, to))) to = next, found = true;
    if (!found) return false;
    const Ways from = ways(p.deck, p.x, p.y);
    for (int tries = 0; tries < 20; ++tries) {
        const int x = to * kSegmentCellsAlong + fall_.next() % kSegmentCellsAlong;
        const int y = fall_.next() % kSegmentCellsAcross;
        const int cell = grid_cell(x, y);
        if (blocked(p.deck, x, y) || from.steps[static_cast<size_t>(cell)] < 0) continue;
        p.job = Peep::Job::kFlee, p.target = cell, p.place = -1, p.since = -1, p.partner = 0, p.thieving = false;
        change(p, data_.mood("MOOD_INC_FLEE", p.race));
        return true;
    }
    return false;
}

void World::meteor_shower(Deck deck, int segment, int quantity) {
    if (span_.has(segment) && quantity > 0) showers_.push_back({deck, segment, quantity, {}});
}

// The exe, 0x411F10: of every cell with a room so many in 16 get a blow. Each segment deck has dice of its own.
void World::quake(int strength, std::optional<int> segment, std::optional<Deck> deck) {
    quake_ = {round_, segment, deck};
    for (const Deck d : {Deck::kSub, Deck::kMid, Deck::kBio}) {
        if (deck && d != *deck) continue;
        for (int s = span_.first; s < span_.end(); ++s) {
            if (segment && s != *segment) continue;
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
            if (m.distance >= -kGoesOff) {
                shower.falling.push_back(m);
                continue;
            }
            // The line goes on below the floor, towards the start of the ring and the far wall.
            const auto cell = [](int units) {
                return static_cast<int>(std::floor(static_cast<double>(units) / kUnits));
            };
            strike(shower.deck, cell(m.x * kUnits + kUnits / 2 + m.distance),
                   std::clamp(cell(m.y * kUnits + kUnits / 2 - m.distance), 0, kSegmentCellsAcross - 1));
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
    const int left = x - kReachBefore, top = y - kReachBefore;
    const auto within = [&](Deck d, int cx, int cy) {
        return d == deck && cx >= left && cx < left + kReach && cy >= top && cy < top + kReach;
    };
    for (int cy = std::max(0, top); cy < std::min(kSegmentCellsAcross, top + kReach); ++cy)
        for (int cx = left; cx < left + kReach; ++cx)
            if (span_.has(segment_of(cx)))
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
    blasts_.push_back({deck, x, y, round_, true});
}

}  // namespace startopia
