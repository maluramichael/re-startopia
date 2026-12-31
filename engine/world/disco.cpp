// The disco: a floor of free size with a flying DJ, three lights and a beat. A guest walks to a free cell of it and
// dances there until it has had its fun (docs/mechanik.md, "Disco").
#include <algorithm>
#include <cmath>
#include <vector>

#include "world/world.h"

namespace startopia {
namespace {

constexpr float kTurnsPerHalf = 1024 / 3.14159265358979f;  // 2048 per turn

int heading_to(float dx, float dy) {
    return static_cast<int>(std::lround(std::atan2(-dx, dy) * kTurnsPerHalf)) & 2047;
}

}  // namespace

// The exe, 0x456F50.
void World::new_record(DiscoShow& show) const {
    show.tempo = static_cast<float>(tuned_real("DISCO_SLOWEST", 0.04f) +
                                    (show.dice.next() & 0xFF) * tuned_real("DISCO_BEAT_VARY", 0.000156863f));
    show.track = tuned("DISCO_SHORTEST", 100) + show.dice.next() % std::max(1, tuned("DISCO_TRACK_VARY", 75));
}

// The exe, 0x456D20: DJ and lights start over the room's first cell, each light a step higher than the one before.
void World::open_disco(Room& room) const {
    DiscoShow& show = room.disco;
    show.dice.state = static_cast<uint32_t>(room.at.y * 0x10000 + (room.at.x & 0xFFFF)) * 2 + 1;
    for (int i = 0; i < DiscoShow::kBots; ++i) {
        DiscoBot& bot = show.bots[static_cast<size_t>(i)];
        const float up = static_cast<float>(i ? tuned_real("DISCO_LIGHTBOT_MIN_ALT", 717) +
                                                    (i - 1) * tuned_real("DISCO_LIGHTBOT_ALT_STEP", 100)
                                              : tuned_real("DISCO_DJ_MIN_ALT", 196));
        bot.at = {(room.at.x + 0.5f) * 256, (room.at.y + 0.5f) * 256, up};
        bot.before = bot.at;
    }
    new_record(show);
}

// The exe, 0x456400: it turns, takes on the speed it wants bit by bit and drifts until the time is up or a wall stops
// it, then wants another. It stays a cell from the walls.
void World::wander(Room& room, int which) const {
    DiscoShow& show = room.disco;
    DiscoBot& bot = show.bots[static_cast<size_t>(which)];
    const int angle_time = tuned("DISCO_DJ_ANGLE_TIME", 12);
    const int angle_vary = std::max(1, tuned("DISCO_DJ_ANGLE_TIME_VARY", 50));
    if (--bot.turns <= 0) {
        const int dangle = std::max(1, tuned("DISCO_DJ_DANGLE", 120));
        bot.turn = show.dice.next() % dangle - dangle / 2;
        bot.turns = angle_time + show.dice.next() % angle_vary;
    }
    bot.heading = (bot.heading + bot.turn) & 2047;
    const float accel = static_cast<float>(tuned_real("DISCO_DJ_ACCEL", 0.12f));
    for (size_t i = 0; i < 3; ++i) bot.speed[i] += std::clamp(bot.wanted[i] - bot.speed[i], -accel, accel);
    const float low[2] = {(room.at.x + 1) * 256.0f, (room.at.y + 1) * 256.0f};
    const float high[2] = {(room.at.x + room.size.along - 1) * 256.0f, (room.at.y + room.size.across - 1) * 256.0f};
    // Takes what would lead out of the room from a speed; whether there was any.
    const auto stopped = [&](std::array<float, 3>& speed) {
        bool hit = false;
        for (size_t i = 0; i < 2; ++i)
            if ((bot.at[i] <= low[i] && speed[i] < 0) || (bot.at[i] >= high[i] && speed[i] > 0))
                speed[i] = 0, hit = true;
        return hit;
    };
    const bool hit = stopped(bot.speed);
    for (size_t i = 0; i < 3; ++i) bot.at[i] += bot.speed[i];
    // The lights keep their height.
    if (which)
        bot.at[2] = bot.before[2];
    else
        bot.at[2] = std::clamp(bot.at[2], static_cast<float>(tuned_real("DISCO_DJ_MIN_ALT", 196)),
                               static_cast<float>(tuned_real("DISCO_DJ_MAX_ALT", 484)));
    if (!hit && --bot.drifts > 0) return;
    const float fastest = static_cast<float>(tuned_real("DISCO_DJ_SPEED", 80));
    for (int tries = 0; tries < 20; ++tries) {
        for (float& v : bot.wanted) v = fastest * ((show.dice.next() & 0xFF) / 255.0f - 0.5f);
        bot.drifts = angle_time + show.dice.next() % angle_vary;
        if (!stopped(bot.wanted)) return;
    }
}

// A round of a disco (the exe, 0x457140). The record only runs while the room works.
void World::play_disco(Room& room) {
    if (!room.built()) return;
    DiscoShow& show = room.disco;
    if (!show.dice.state) open_disco(room);
    for (DiscoBot& bot : show.bots) bot.before = bot.at;
    show.fresh = false;
    if (!room.working()) return;
    for (int i = 0; i < DiscoShow::kBots; ++i) wander(room, i);
    if (--show.track <= 0) new_record(show), show.fresh = true;
    for (show.beat += show.tempo * show.pitch; show.beat >= 1; show.beat -= 1)
        // Now and then the DJ does something else on the beat: one of six, of which its model has four.
        if (!(show.dice.next() & 0xC)) show.take = show.dice.next() % 6;
    room.wear = std::min(kWearMost, room.wear + tuned("DISCO_DAMAGE", 0));

    // A worn disco now and then drags its record down or winds it up, and lets it come back.
    const float rate = static_cast<float>(tuned_real("DISCO_PITCHBEND_RATE", 1.01f));
    if (show.pitch == 1) {
        if (room.wear > tuned("DISCO_DAMAGE_DISPLAY", 10000) &&
            show.dice.next() % 0x1FFF < tuned("DISCO_DAMAGE_DISPLAY_CHANCE", 20)) {
            show.rising = show.dice.next() & 0x10;
            show.pitch = show.rising ? 1.00001f : 0.99999f;
        }
        return;
    }
    const bool was_above = show.pitch > 1;
    show.pitch = show.rising ? show.pitch * rate : show.pitch / rate;
    if (show.pitch >= tuned_real("DISCO_PITCHBEND_MAX", 2)) show.rising = false;
    if (show.pitch <= tuned_real("DISCO_PITCHBEND_MIN", 0.5f)) show.rising = true;
    // Back through the right speed, it stays there.
    if (show.rising != was_above && (show.pitch > 1) != was_above) show.pitch = 1;
}

// Where somebody in a disco dances, or the cell before the door on its way out.
std::array<float, 2> World::floor_position(const Peep& p) const {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    if (p.act == Peep::kGoesOff || p.place < 0) return {p.x + 0.5f, p.y + 0.5f};
    const int column = p.place % room.size.along, row = p.place / room.size.along;
    return {room.at.x + column + 0.5f + p.spot[2] / 256.0f, room.at.y + row + 0.5f + p.spot[3] / 256.0f};
}

// The exe, 0x4574F0: any cell without furniture and without another dancer, and not quite in its middle.
void World::enter_disco(Peep& p) {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    std::vector<bool> taken(static_cast<size_t>(room.size.along * room.size.across));
    const auto take = [&](int cell) {
        if (cell >= 0 && cell < static_cast<int>(taken.size())) taken[static_cast<size_t>(cell)] = true;
    };
    for (const Fitting& piece : room.at.fittings)
        if (piece.type != "door")
            for (const auto& cell : fitting_cells(piece))
                take((cell[1] - room.at.y) * room.size.along + cell[0] - room.at.x);
    for (const Peep& o : peeps_)
        if (o.number != p.number && o.job == Peep::Job::kUse && o.target == p.target && o.act == Peep::kDances)
            take(o.place);
    std::vector<int> free;
    for (int cell = 0; cell < static_cast<int>(taken.size()); ++cell)
        if (!taken[static_cast<size_t>(cell)]) free.push_back(cell);
    if (free.empty()) {
        p.job = Peep::Job::kIdle;
        return;
    }
    p.place = free[dice_.next() % free.size()];
    const int spread = std::max(1, tuned("DISCO_SPACE_RANDOMISER", 100));
    const int dx = dice_.next() % spread - spread / 2, dy = dice_.next() % spread - spread / 2;
    p.spot = {p.x * 256 + 128, p.y * 256 + 128, dx, dy};
    p.act = Peep::kDances;
}

bool World::dancing(const Peep& p) const {
    return p.act == Peep::kDances && p.busy >= walk_in(p);
}

// Towards another dancer, or the middle of the floor (the exe, 0x457B60).
void World::face_dancer(Peep& p) {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    std::vector<std::array<float, 2>> others;
    for (const Peep& o : peeps_)
        if (o.number != p.number && o.job == Peep::Job::kUse && o.target == p.target && dancing(o))
            others.push_back(floor_position(o));
    const std::array<float, 2> from = floor_position(p);
    const std::array<float, 2> to =
        others.empty() ? std::array<float, 2>{room.at.x + room.size.along / 2.0f, room.at.y + room.size.across / 2.0f}
                       : others[dice_.next() % others.size()];
    p.charge = heading_to(to[0] - from[0], to[1] - from[1]);
}

void World::dance(Peep& p) {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    ++p.busy;
    if (p.act == Peep::kGoesOff) {
        if (p.busy >= walk_in(p)) p.job = Peep::Job::kIdle, p.place = -1, p.act = Peep::kVisits;
        return;
    }
    const bool had_it = p.needs[kFun] >= kNeedMost && tuned("PEEP_DANCE_STOP_WHEN_FUN_MAX", 1);
    // assumption: something urgent takes it off the floor, as out of a bar.
    if (!room.working() || had_it || (p.busy % kRoundsPerSecond == 0 && in_a_hurry(p))) {
        // A visitor pays when it goes, and walks to the door from where it stands.
        if (!p.resident) pay(p, room, visit_price(room));
        const std::array<float, 2> at = floor_position(p);
        p.spot = {static_cast<int>(std::lround(at[0] * 256)), static_cast<int>(std::lround(at[1] * 256)), 0, 0};
        p.busy = 0, p.act = Peep::kGoesOff;
        return;
    }
    if (p.busy == walk_in(p) || (room.disco.fresh && p.busy > walk_in(p))) face_dancer(p);
}

// Once a second. A worn floor does less good: between the two rows by how worn it is (the exe, 0x4BDE10).
void World::feel_dancing(Peep& p) {
    if (!dancing(p)) return;
    change(p, worn_mood("MOOD_INC_DANCING", rooms_[static_cast<size_t>(p.target)], p.race));
}

std::vector<int> World::worn_mood(const std::string& name, const Room& room, const std::string& race) const {
    const std::vector<int>&sound = data_.mood(name, race), &broken = data_.mood(name + "_DAMAGED", race);
    const float worn = static_cast<float>(room.wear) / kWearMost;
    std::vector<int> by(std::min(sound.size(), broken.size()));
    for (size_t i = 0; i < by.size(); ++i)
        by[i] = static_cast<int>(std::lround(sound[i] + (broken[i] - sound[i]) * worn));
    return by;
}

}  // namespace startopia
