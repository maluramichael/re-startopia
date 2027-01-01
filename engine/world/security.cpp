// Crime and what is done about it (docs/engine/fighting.md, "Security"): security scuzzers patrol, arrest and defuse,
// prisoners serve their sentence in the cells of a brig, guards at the security control keep watch, and spies kill
// residents or lay bombs.
#include <algorithm>
#include <cmath>

#include "world/world.h"

namespace startopia {
namespace {

// How far a security scuzzer looks on its patrol, and how far one hears of a deed it did not see (the exe, 0x43AEC0 and
// 0x433F70), in cells.
constexpr int kSight = 3, kHearing = 9, kWholeDeck = kRingCells + kSegmentCellsAcross;
// How far one is sent to a bomb: without anybody at the security control, and with it (the exe, 0x404420).
constexpr int kBombNear = 3, kBombFar = 5;
// assumption: a second to talk somebody into coming along, two for a bomb; the original waits for the takes to end.
constexpr int kDefuseRounds = 12;
// A convict that stands around for so long starts trouble (the exe, 0x428010).
constexpr int kTroubleRounds = 100;
// assumption: a spy that has been seen is a criminal of the level from which the security takes notice of one, the
// exe's CRIME_SECURITY_LEVEL.
constexpr int kSpyCrime = 50;
constexpr int kRange = 3;        // of an assassin's laser, assumption
constexpr int kBombFuse = 300;   // of a saboteur's bomb (the exe, 0x429D50)
constexpr int kGuardPlaces = 6;  // of the security control (the exe, 0x474C40)
// assumption: the rounds the Security Column takes to come out, and from one of its shots to the next.
constexpr int kColumnRise = 8, kColumnShot = 8;
constexpr double kCellUnits = 256;  // of the model

int apart(const Walker& a, int x, int y) {
    return std::max(std::abs(way_along(x, a.x)), std::abs(a.y - y));
}

bool brig(const Room& room) {
    return room.at.type == "brig";
}

}  // namespace

std::optional<RoomPlacement> brig_plan(const World& world, int cells_a_row) {
    RoomPlacement room{"brig", 0, 0, Deck::kSub, 0};
    room.along = 2 * cells_a_row, room.across = 7;
    for (room.y = 1; room.y < kSegmentCellsAcross - 1; ++room.y)
        for (int x = world.span(Deck::kSub).first_cell() + 1; x < world.span(Deck::kSub).end_cell() - 1; ++x) {
            room.x = cell_on_ring(x);
            if (!world.can_place(room)) continue;
            room.fittings = {{"door", room.x, room.y + 3, 3}, {"door", room.x + room.along - 1, room.y + 3, 1}};
            for (int i = 0; i < cells_a_row; ++i) {
                room.fittings.push_back({"cell", room.x + 2 * i, room.y, 0});
                room.fittings.push_back({"cell", room.x + 2 * i + 1, room.y + 6, 2});
            }
            return room;
        }
    return std::nullopt;
}

int World::police_count() const {
    return cargo(kBeamedScuzzer, kPoliceScutter) +
           static_cast<int>(
               std::count_if(scuzzers_.begin(), scuzzers_.end(), [](const Scuzzer& s) { return s.police; }));
}

int World::convict_count() const {
    return static_cast<int>(std::count_if(peeps_.begin(), peeps_.end(), [](const Peep& p) { return p.crime < 0; }));
}

int World::guards() const {
    return static_cast<int>(std::count_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        if (p.job != Peep::Job::kUse) return false;
        const Room& room = rooms_[static_cast<size_t>(p.target)];
        return room.at.type == "securitycontrol" && room.working();
    }));
}

bool World::cell_taken(int room, int place) const {
    return std::any_of(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        return (p.job == Peep::Job::kGo || p.job == Peep::Job::kUse) && p.target == room && p.place == place;
    });
}

int World::free_cells() const {
    int free = 0;
    for (size_t i = 0; i < rooms_.size(); ++i) {
        if (!brig(rooms_[i]) || !rooms_[i].working()) continue;
        const std::vector<Fitting>& pieces = rooms_[i].at.fittings;
        for (size_t k = 0; k < pieces.size(); ++k)
            free += pieces[k].type == "cell" && !cell_taken(static_cast<int>(i), static_cast<int>(k));
    }
    return free;
}

// The exe, 0x453660: any of the free ones.
std::array<int, 2> World::find_cell(const Peep& p) {
    const Ways from = ways(p.deck, p.x, p.y);
    std::vector<std::array<int, 2>> free;
    for (size_t i = 0; i < rooms_.size(); ++i) {
        const Room& room = rooms_[i];
        if (!brig(room) || room.at.deck != p.deck || !room.working()) continue;
        const std::vector<int> doors = entrances(room);
        if (std::none_of(doors.begin(), doors.end(), [&](int cell) { return from.steps[cell] >= 0; })) continue;
        for (size_t k = 0; k < room.at.fittings.size(); ++k)
            if (room.at.fittings[k].type == "cell" && !cell_taken(static_cast<int>(i), static_cast<int>(k)))
                free.push_back({static_cast<int>(i), static_cast<int>(k)});
    }
    if (free.empty()) return {-1, -1};
    return free[static_cast<size_t>(watch_.next()) % free.size()];
}

float World::cell_door(const Peep& p, float fraction) const {
    const float way = static_cast<float>(walk_in(p)), busy = static_cast<float>(p.busy) + fraction;
    const float shut = p.busy < 0 ? -busy - way : busy - way;  // rounds of the door's way that keep it from being open
    return 1 - std::clamp(shut / kCellDoorRounds, 0.0f, 1.0f);
}

// assumption: evenly from the mind it came with down to where it leaves.
float World::restless(const Peep& p) const {
    const int leaves = data_.mood("CUTOFF_LEAVE", p.race)[kMind], came = data_.mood("MOOD_AT_BIRTH", p.race)[kMind];
    return std::clamp(static_cast<float>(came - p.needs[kMind]) / static_cast<float>(std::max(1, came - leaves)), 0.0f,
                      1.0f);
}

bool World::locked_up(const Peep& p) const {
    return p.job == Peep::Job::kUse && brig(rooms_[static_cast<size_t>(p.target)]) && cell_door(p) <= 0;
}

// The pieces of a brig got other numbers. Whose cell is gone is free.
void World::move_prisoners(int room, const std::vector<Fitting>& fittings) {
    const std::vector<Fitting>& before = rooms_[static_cast<size_t>(room)].at.fittings;
    for (Peep& p : peeps_) {
        if ((p.job != Peep::Job::kGo && p.job != Peep::Job::kUse) || p.target != room || p.place < 0) continue;
        const Fitting& own = before[static_cast<size_t>(p.place)];
        const auto now = std::find_if(fittings.begin(), fittings.end(), [&](const Fitting& f) {
            return f.type == own.type && f.x == own.x && f.y == own.y && f.quarter_turns == own.quarter_turns;
        });
        p.place = now == fittings.end() ? -1 : static_cast<int>(now - fittings.begin());
        if (p.place < 0) p.job = Peep::Job::kIdle, p.busy = 0;
    }
}

// The exe, 0x42A0C0. Everybody who has served counts as rehabilitated, an ordinary criminal as well, and then leaves
// the station if the player does not hire it on its way out.
void World::serve(Peep& p) {
    const int way = walk_in(p);
    if (p.busy < 0) {
        if (++p.busy < 0) return;
        p.job = p.resident ? Peep::Job::kIdle : Peep::Job::kLeave;
        p.place = -1;
        return;
    }
    if (++p.busy <= way + kCellDoorRounds) return;
    change(p, data_.mood("MOOD_INC_IN_PRISON", p.race));
    if ((p.busy - way) % kSentenceRounds == 0) p.crime -= (p.crime > 0) - (p.crime < 0);
    if (p.crime) return;
    p.spy = Peep::kNoSpy;
    p.busy = -(way + kCellDoorRounds);
    tally(rehabs_, p);
}

bool World::send_police(const Peep& p, int within) {
    const Ways from = ways(p.deck, p.x, p.y);
    Scuzzer* nearest = nullptr;
    for (Scuzzer& s : scuzzers_) {
        if (!s.police || s.deck != p.deck) continue;
        if (s.job == Scuzzer::Job::kArrest && s.target == p.number) return true;
        if ((s.job != Scuzzer::Job::kIdle && s.job != Scuzzer::Job::kPatrol) || !s.battery ||
            apart(s, p.x, p.y) > within || from.steps[grid_cell(s.x, s.y)] < 0)
            continue;
        if (!nearest || from.steps[grid_cell(s.x, s.y)] < from.steps[grid_cell(nearest->x, nearest->y)]) nearest = &s;
    }
    if (!nearest) return false;
    nearest->job = Scuzzer::Job::kArrest, nearest->target = p.number;
    return true;
}

// The exe, 0x433F70: each guard has its chance. assumption: skill and dedication count from 1/6 to 1.
void World::witness(Peep& p) {
    bool seen = false;
    for (const Peep& guard : peeps_) {
        if (guard.job != Peep::Job::kUse) continue;
        const Room& room = rooms_[static_cast<size_t>(guard.target)];
        if (room.at.type != "securitycontrol" || !room.working()) continue;
        const double eye = tuned("SECURITY_SPOTTINGNESS", 1) * (guard.talent[0] + 1) * (guard.talent[1] + 1) / 36.0;
        seen |= watch_.next() < 0x8000 * eye / (1 + eye);
    }
    const bool heard = std::any_of(scuzzers_.begin(), scuzzers_.end(), [&](const Scuzzer& s) {
        return s.police && s.battery && s.deck == p.deck && apart(s, p.x, p.y) <= kHearing;
    });
    if (!seen && !heard) return;
    if (p.spy) p.crime = std::max(p.crime, kSpyCrime);
    send_police(p, seen ? kWholeDeck : kHearing);
}

// The exe, 0x433F70 without its flag for the security control: a police droid within earshot comes, to a hired
// offender one from anywhere on the deck.
void World::alarm_police(const Peep& p) {
    send_police(p, p.resident ? kWholeDeck : kHearing);
}

// What is within sight: a bomb first, then the nearest criminal. A convict only if there is a cell for it.
void World::search(Scuzzer& s) {
    const Ways from = ways(s.deck, s.x, s.y);
    const auto taken = [&](Scuzzer::Job job, int target) {
        return std::any_of(scuzzers_.begin(), scuzzers_.end(), [&](const Scuzzer& other) {
            return &other != &s && other.job == job && other.target == target;
        });
    };
    int nearest = -1;
    const auto offer = [&](Scuzzer::Job job, int target, int x, int y) {
        const int steps = from.steps[grid_cell(x, y)];
        if (apart(s, x, y) > kSight || steps < 0 || (nearest >= 0 && steps >= nearest) || taken(job, target)) return;
        nearest = steps, s.job = job, s.target = target;
    };
    for (const PortablePlacement& p : portables)
        if (p.fuse && p.deck == s.deck) offer(Scuzzer::Job::kDefuse, grid_cell(p.x, p.y), p.x, p.y);
    if (nearest >= 0) return;
    const bool room_for_convicts = free_cells() > 0;
    for (const Peep& p : peeps_)
        if (p.crime && p.deck == s.deck && p.job != Peep::Job::kUse && (p.crime > 0 || room_for_convicts) &&
            !(p.job == Peep::Job::kGo && brig(rooms_[static_cast<size_t>(p.target)])))
            offer(Scuzzer::Job::kArrest, p.number, p.x, p.y);
}

// The exe, 0x43B6F0: into a free cell; without one a convict is let go again and a criminal has to leave.
void World::seize(Scuzzer& s, Peep& victim) {
    const auto [room, place] = find_cell(victim);
    victim.halted = 0, victim.partner = 0, victim.thieving = victim.patient = false;
    if (room >= 0) {
        victim.job = Peep::Job::kGo;
        victim.target = room, victim.place = place, victim.since = -1;
        s.job = Scuzzer::Job::kEscort;
        return;
    }
    s.job = Scuzzer::Job::kIdle;
    if (victim.crime < 0) return;
    victim.resident = false;
    victim.job = Peep::Job::kLeave;
}

// The free cells beside that one on the player's part of the deck.
std::vector<int> World::free_around(Deck deck, int x, int y) const {
    std::vector<int> cells;
    for (const auto& [dx, dy] : {std::array<int, 2>{0, -1}, {1, 0}, {0, 1}, {-1, 0}})
        if (span(deck).has(segment_of(x + dx)) && y + dy >= 0 && y + dy < kSegmentCellsAcross &&
            !blocked(deck, x + dx, y + dy))
            cells.push_back(grid_cell(x + dx, y + dy));
    return cells;
}

// To the peep it is to arrest or to lead to the brig.
void World::catch_peep(Scuzzer& s) {
    using Job = Scuzzer::Job;
    Peep* const victim = peep(s.target);
    const bool led = victim && victim->job == Peep::Job::kGo && brig(rooms_[static_cast<size_t>(victim->target)]);
    // assumption: the temple is open, so a scuzzer that was sent for somebody fetches it out of there.
    const bool indoors =
        victim && victim->job == Peep::Job::kUse && rooms_[static_cast<size_t>(victim->target)].at.type != "temple";
    if (!victim || victim->deck != s.deck || (s.job == Job::kEscort ? !led : led || !victim->crime) || indoors) {
        s.job = Job::kIdle;
        return;
    }
    std::vector<int> cells = free_around(s.deck, victim->x, victim->y);
    cells.push_back(grid_cell(victim->x, victim->y));
    const int there = approach(s, cells);
    if (there < 0) s.job = Job::kIdle;
    if (s.job != Job::kArrest) return;
    victim->halted = round_ + kRoundsPerCell;  // it waits for the scuzzer
    if (there > 0) seize(s, *victim);
}

// To the bomb, and a while beside it until it is safe.
void World::go_defuse(Scuzzer& s) {
    using Job = Scuzzer::Job;
    const int x = grid_x(s.target), y = grid_y(s.target);
    const auto bomb = std::find_if(portables.begin(), portables.end(), [&](const PortablePlacement& p) {
        return p.fuse && p.deck == s.deck && p.x == x && p.y == y;
    });
    const int there = bomb == portables.end() ? -1 : approach(s, free_around(s.deck, x, y));
    if (there < 0) s.job = Job::kIdle, s.busy = 0;
    if (there <= 0) return;
    if (x != s.x || y != s.y) s.heading = way_along(s.x, x) > 0 ? 1536 : x != s.x ? 512 : y > s.y ? 0 : 1024;
    if (++s.busy < kDefuseRounds) return;
    bomb->fuse = 0;
    ++revision_;
    s.job = Job::kIdle, s.busy = 0;
}

void World::police(Scuzzer& s) {
    using Job = Scuzzer::Job;
    if ((s.job == Job::kIdle || s.job == Job::kPatrol) && low(s) && charger_ready(s.deck)) choose(s);
    if (s.job == Job::kCharge) {
        const int there = wanted(s) ? approach(s, places(s)) : -1;
        if (there > 0) face(s, rooms_[static_cast<size_t>(s.target)]), work(s);
        if (there < 0) s.job = Job::kIdle;
        return;
    }
    if (work_lock(s)) return;
    if (s.job == Job::kIdle || s.job == Job::kPatrol) search(s);

    if (s.job == Job::kArrest || s.job == Job::kEscort) return catch_peep(s);
    if (s.job == Job::kDefuse) return go_defuse(s);
    // To some cell in the neighbourhood, and on to the next (the exe, 0x43B2D0).
    if (s.job == Job::kIdle) {
        const int x = s.x + watch_.next() % 11 - 5, y = s.y + watch_.next() % 11 - 5;
        if (!span(s.deck).has(segment_of(x)) || y < 0 || y >= kSegmentCellsAcross || blocked(s.deck, x, y)) return;
        s.job = Job::kPatrol, s.target = grid_cell(x, y);
    }
    if (approach(s, {s.target})) s.job = Job::kIdle;
}

int World::guard_place(const Peep& p, int room) const {
    for (int place = 0; place < kGuardPlaces; ++place)
        if (std::none_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                return o.number != p.number && o.target == room && o.place == place &&
                       (o.job == Peep::Job::kGo || o.job == Peep::Job::kUse);
            }))
            return place;
    return -1;
}

bool World::stand_guard(Peep& p) {
    if (!count("securitycontrol")) return false;
    const Ways to = ways(p.deck, p.x, p.y);
    for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
        const Room& room = rooms_[static_cast<size_t>(i)];
        if (room.at.type != "securitycontrol" || room.at.deck != p.deck || !room.working()) continue;
        const std::vector<int> cells = entrances(room);
        const int place = guard_place(p, i);
        if (place < 0 || std::none_of(cells.begin(), cells.end(), [&](int cell) { return to.steps[cell] >= 0; }))
            continue;
        p.job = Peep::Job::kGo, p.target = i, p.place = place, p.since = -1;
        return true;
    }
    return false;
}

// Neither convicts nor spies look after their needs (the exe, 0x428010).
void World::plot(Peep& p) {
    if (!p.resident && p.needs[kMind] <= data_.mood("CUTOFF_LEAVE", p.race)[0]) {
        p.job = Peep::Job::kLeave;
        return;
    }
    if (p.crime < 0) {
        if (!p.idle) p.idle = round_;
        if (round_ - p.idle < kTroubleRounds) return;
        p.idle = round_;
        if (free_cells()) send_police(p, kWholeDeck);
        return;
    }
    if (round_ < p.acts) return;
    p.acts = round_ + tuned("SPY_NAUGHTINESS_DELAY", 60) * kRoundsPerSecond;
    if (p.spy == Peep::kAssassin) {
        // The exe, 0x429BF0: residents only, those of its own race first, then race after race. assumption: of one race
        // the healthiest.
        constexpr int kRaceCount = static_cast<int>(std::size(kRaces));
        const auto race_of = [](const std::string& race) {
            return static_cast<int>(std::find(std::begin(kRaces), std::end(kRaces), race) - std::begin(kRaces));
        };
        const int own = race_of(p.race);
        const Peep* victim = nullptr;
        int best = kRaceCount;
        for (const Peep& o : peeps_) {
            if (o.number == p.number || !o.resident || o.spy || o.deck != p.deck) continue;
            const int order = (race_of(o.race) - own + kRaceCount) % kRaceCount;
            if (order < best || (order == best && victim && o.needs[kBody] > victim->needs[kBody]))
                victim = &o, best = order;
        }
        if (!victim) return;
        p.job = Peep::Job::kAttack, p.target = victim->number, p.busy = 0;
        return;
    }
    std::vector<int> rooms;
    for (int i = 0; i < static_cast<int>(rooms_.size()); ++i)
        if (rooms_[static_cast<size_t>(i)].at.deck == p.deck && rooms_[static_cast<size_t>(i)].working())
            rooms.push_back(i);
    if (rooms.empty()) return;
    p.job = Peep::Job::kPlant, p.target = rooms[static_cast<size_t>(watch_.next()) % rooms.size()];
}

// The exe, 0x4A7F30, 0x4A8840 and 0x5B96CE: one shot per run of the race's attack take, 6 rounds a second, and two more
// rounds to aim anew. The takes "firelazer" (gor: "lazerfire") of the models, in frames of 30 a second.
int since_shot(const std::string& race, int busy) {
    constexpr std::pair<const char*, int> kFrames[] = {{"salt_hog", 9}, {"grey", 8},       {"gor", 8},
                                                       {"targ", 6},     {"karmarama", 10}, {"zedem_monk", 4}};
    int fifths = 5 * kShotRounds;  // of a round from one shot to the next
    for (const auto& [name, frames] : kFrames)
        if (race == name) fifths = frames + 10;
    const int shots = 5 * busy / fifths;
    return shots ? busy - (shots * fifths + 4) / 5 : -1;
}

bool World::attack(Peep& p) {
    Peep* const victim = peep(p.target);
    if (!victim || hidden(*this, *victim)) return false;
    // To another deck it follows only whom it has been set on.
    if (victim->deck != p.deck) return victim->marked[static_cast<size_t>(p.side)] && ride(p, victim->deck) >= 0;
    // Whoever shoots back stops once the other is no danger any more: led away, or it never was a criminal.
    const bool led = victim->job == Peep::Job::kGo && brig(rooms_[static_cast<size_t>(victim->target)]);
    if (!p.spy && p.side == victim->side && (led || (!victim->spy && victim->crime <= 0))) return false;
    // An agent's laser is short; a fight is held at the exe's distance: from PEEP_FIGHTING_TOO_FAR on it comes closer,
    // up to PEEP_FIGHTING_FURTHEST_ACCEPTABLE.
    const int far = tuned("PEEP_FIGHTING_TOO_FAR", 2000) / static_cast<int>(kCellUnits);
    const int close = tuned("PEEP_FIGHTING_FURTHEST_ACCEPTABLE", 1700) / static_cast<int>(kCellUnits);
    const int reach = p.spy ? kRange : p.busy ? far : close;
    // Without a line of fire the original drops the goal, and the peep strolls until it has one (0x4A7F30, 0x4AAB80).
    // assumption: ours walks on towards the victim instead, or a fighter called to it would stand for ever.
    if (apart(p, victim->x, victim->y) > reach || !line_of_fire(p.deck, p.x, p.y, victim->x, victim->y)) {
        p.busy = 0;
        return approach(p, {grid_cell(victim->x, victim->y)}) >= 0;
    }
    const double kTurn = 1024 / 3.14159265358979;
    if (victim->x != p.x || victim->y != p.y)
        p.heading =
            static_cast<int>(std::lround(std::atan2(way_along(victim->x, p.x), victim->y - p.y) * kTurn)) & 2047;
    if (since_shot(p.race, ++p.busy) != 0) return true;
    hurt(*victim, laser_power(p, victim->x, victim->y));
    react(*victim, Peep::Job::kAttack, p.number);
    if (p.spy || p.crime > 0) witness(p);
    if (p.spy || p.crime > 0 || p.side != victim->side) rally(p);
    return true;
}

// The exe, 0x433F70: a loyal resident of a fighting race within PEEP_FIGHT_PICKUP joins in. assumption: at each shot
// with a chance of one in PEEP_FIGHT_LOYAL to PEEP_FIGHT_UNLOYAL by its loyalty.
void World::rally(const Peep& shooter) {
    const int within = tuned("PEEP_FIGHT_PICKUP", 2000) / static_cast<int>(kCellUnits);
    const int loyal = tuned("PEEP_FIGHT_LOYAL", 2), unloyal = tuned("PEEP_FIGHT_UNLOYAL", 5);
    for (Peep& p : peeps_) {
        if (p.number == shooter.number || p.side == shooter.side || (!p.side && !p.resident) || !fights(p) || p.spy ||
            p.crime || p.deck != shooter.deck || (p.job != Peep::Job::kIdle && p.job != Peep::Job::kGo) ||
            apart(p, shooter.x, shooter.y) > within)
            continue;
        const int one_in = unloyal + (loyal - unloyal) * std::max(0, p.talent[2]) / kRankMost;
        if (watch_.next() % std::max(1, one_in)) continue;
        p.job = Peep::Job::kAttack, p.target = shooter.number, p.busy = 0;
        p.place = -1, p.since = -1, p.partner = 0;
    }
}

// The exe, 0x4A96E0 and 0x4A9960: fighting races, criminals and agents fight back, everybody else panics. Whoever
// fights already, leaves or is under arrest goes on as before.
void World::react(Peep& p, Peep::Job how, int target) {
    const bool to_room = p.job == Peep::Job::kGo || p.job == Peep::Job::kUse;
    if (p.job == Peep::Job::kAttack || p.job == Peep::Job::kSmash || p.job == Peep::Job::kLeave ||
        (to_room && brig(rooms_[static_cast<size_t>(p.target)])))
        return;
    frighten(p.deck, segment_of(p.x), tuned("PEEP_FIGHT_SCARY_FIGHTING", 20));
    if (p.job == Peep::Job::kPanic) {
        ++p.busy;
        return;
    }
    p.place = -1, p.since = -1, p.partner = 0;
    p.thieving = p.patient = false;
    if (p.crime > 0 || p.spy || (!p.crime && fights(p))) {
        p.job = how, p.target = target, p.busy = 0;
        return;
    }
    p.job = Peep::Job::kPanic, p.target = -1;
    p.busy = 1 + watch_.next() % std::max(1, tuned("PANIC_TIME", 4));
}

// The exe, 0x4A99E0: so many runs to a spot up to four cells away in each direction.
void World::panic(Peep& p) {
    if (p.target >= 0 && !approach(p, {p.target})) return;
    p.target = -1;
    if (!p.busy) {
        p.job = Peep::Job::kIdle;
        return;
    }
    --p.busy;
    int x = p.x + watch_.next() % 5, y = p.y + watch_.next() % 5;
    x -= watch_.next() % 5, y -= watch_.next() % 5;
    if (y < 0 || y >= kSegmentCellsAcross) y = p.y;
    if (span(p.deck).has(segment_of(x)) && !blocked(p.deck, x, y)) p.target = grid_cell(x, y);
}

// The exe, 0x4A8A80: from a few cells away at the room, for as long as that goes on shooting at it.
bool World::smash(Peep& p) {
    Room& room = rooms_[static_cast<size_t>(p.target)];
    // What shoots at it, a Security Column, or what it has been set on.
    const bool column = room.at.type == "gunner" && room.working() && room.watches == p.number;
    const bool target = room.marked[static_cast<size_t>(p.side)] && room.built() && room.wear < kWearMost;
    if (!column && !target) return false;
    if (room.at.deck != p.deck) return target && ride(p, room.at.deck) >= 0;
    const int x = room.at.x + room.size.along / 2, y = room.at.y + room.size.across / 2;
    if (apart(p, x, y) > kRange || !line_of_fire(p.deck, p.x, p.y, x, y)) return approach(p, beside(room)) >= 0;
    face(p, room);
    if (since_shot(p.race, ++p.busy) != 0) return true;
    hit(room, laser_power(p, x, y));
    return true;
}

// The exe, 0x40F300, 0x40FA00 and 0x40F440: a laser has its full strength up to a segment from what its side holds,
// two on the nearer half. Fired from farther out it has 0.1, and a beam that flies out of that reach loses
// LASER_EFFECTIVENESS_LOSS (0.8) four times over each round of its flight, down to 0.05. An agent's keeps it all.
double World::laser_power(const Peep& p, int x, int y) const {
    const double least = data_.real("PEEP_LASER_POWER_UNSKILLED"), most = data_.real("PEEP_LASER_POWER_SKILLED");
    double power = least + (most - least) * p.talent[0] / kRankMost;
    if (p.spy) return power;
    x = p.x + way_along(p.x, x);
    const auto holds = [&](int n) {
        return p.side ? (held_[static_cast<size_t>(p.side)] >> (n & 15) & 1) != 0 : span(p.deck).has(n);
    };
    const auto supplied = [&](int at) {
        const int s = segment_of(at), over = within_segment(at) < kSegmentCellsAlong / 2 ? -2 : 2;
        return holds(s) || holds(s - 1) || holds(s + 1) || holds(s + over);
    };
    if (!supplied(p.x)) power = 0.1;
    // A beam flies LASER_SPEED (170) x 4 of the model's units a round and hits a round before it would be there.
    const int longer = std::max(std::abs(x - p.x), std::abs(y - p.y)),
              shorter = std::min(std::abs(x - p.x), std::abs(y - p.y));
    const int rounds = static_cast<int>((longer + shorter / 4.0) * kCellUnits / 680) + 1;
    for (int k = 1; k < rounds - 1; ++k)
        if (!supplied(p.x + (x - p.x) * k / rounds)) power = std::max(0.05, power * 0.4096);
    return power;
}

int World::column_least() const {
    return tuned("GUNNER2_MIN_RANGE", 3);
}

// The exe, 0x474A50 and 0x45C730: the skill and dedication of those at the security controls, a thirtieth each, take
// the range from GUNNER2_MIN_RANGE towards GUNNER2_MAX_RANGE, in whole cells, cut off.
int World::column_range() const {
    int sum = 0;
    for (const Peep& p : peeps_) {
        if (p.job != Peep::Job::kUse) continue;
        const Room& room = rooms_[static_cast<size_t>(p.target)];
        if (room.at.type == "securitycontrol" && room.working()) sum += p.talent[0] + p.talent[1];
    }
    const int least = column_least(), most = tuned("GUNNER2_MAX_RANGE", 8);
    return least + static_cast<int>((most - least) * std::min(1.0, sum / 30.0));
}

// The exe, 0x45C730: the Security Column comes out for whoever is near, an agent before anybody else, and shoots the
// agents. A criminal it sees it reports to the security scuzzers instead, now and then. assumption: it looks around
// once a second, and it leaves a prisoner on its way to the cell alone.
void World::watch(size_t index) {
    Room& room = rooms_[index];
    const int range = column_range(), hold = range * static_cast<int>(tuned("GUNNER2_SHOOTING_RANGE", 2));
    const double cx = room.size.along / 2.0 - 0.5,  // from the room's first cell
        cy = room.at.y + room.size.across / 2.0 - 0.5;
    const auto away = [&](const Peep& p) { return std::hypot(way_along(room.at.x, p.x) - cx, p.y - cy); };
    const auto in_sight = [&](const Peep& p, int within) {
        const bool led = p.job == Peep::Job::kGo && brig(rooms_[static_cast<size_t>(p.target)]);
        return p.deck == room.at.deck && !led && !hidden(*this, p) && away(p) <= within;
    };
    const Peep* old = room.watches ? peep(room.watches) : nullptr;
    if (old && (!room.working() || !in_sight(*old, hold))) old = nullptr;
    int watches = old ? old->number : 0;
    if (room.working() && round_ % kRoundsPerSecond == 0) {
        double best = old && (old->spy || old->side || old->marked[0]) ? away(*old) : 1e9;
        const Peep* nearest = nullptr;
        double near = 1e9;
        for (const Peep& p : peeps_) {
            if (!in_sight(p, range)) continue;
            if (p.crime > 0 && watch_.next() % 1000 < 50 && send_police(p, kWholeDeck)) continue;
            if ((p.spy || p.side || p.marked[0]) && away(p) < best) best = away(p), watches = p.number;
            if (away(p) < near) near = away(p), nearest = &p;
        }
        if (!watches && nearest) watches = nearest->number;
    }
    if (!watches != !room.watches) room.roused = round_;
    room.watches = watches;
    Peep* const victim = watches ? peep(watches) : nullptr;
    if (!victim || !(victim->spy || victim->side || victim->marked[0]) || round_ - room.roused < kColumnRise ||
        round_ - room.fired < kColumnShot)
        return;
    room.fired = round_;
    hurt(*victim, tuned("BLAST_AMT_GUNNER", 10));
    react(*victim, Peep::Job::kSmash, static_cast<int>(index));
}

// The exe, 0x429D50.
bool World::plant(Peep& p) {
    const int there = approach(p, beside(rooms_[static_cast<size_t>(p.target)]));
    if (there <= 0) return there == 0;
    if (free_cell(p.deck, p.x, p.y)) {
        PortablePlacement bomb{"bomb", "", p.x, p.y, p.deck, 0};
        bomb.fuse = round_ + kBombFuse;
        add_portable(bomb);
        witness(p);
    }
    return false;
}

// The exe, 0x4A9140.
void World::hurt(Peep& p, double power) {
    if (p.crime > 0 || p.spy) power *= data_.real("CRIMINALS_ARMOUR");
    std::vector<int> by = data_.mood("MOOD_HIT_BY_LASER", p.race);
    for (int& v : by) v = static_cast<int>(v * power);
    change(p, by);
    frighten(p.deck, segment_of(p.x), tuned("PEEP_FIGHT_SCARY_HITBY", 20));
}

void World::tick_bombs() {
    for (size_t i = 0; i < portables.size();) {
        const PortablePlacement bomb = portables[i];
        if (!bomb.fuse || round_ < bomb.fuse) {
            ++i;
            continue;
        }
        remove_portable(i);
        blast(bomb);
    }
    if (round_ % kRoundsPerSecond) return;
    const int within = guards() ? kBombFar : kBombNear;
    for (const PortablePlacement& p : portables) {
        if (!p.fuse) continue;
        const int cell = grid_cell(p.x, p.y);
        Scuzzer* nearest = nullptr;
        for (Scuzzer& s : scuzzers_) {
            if (!s.police || s.deck != p.deck || !s.battery) continue;
            if (s.job == Scuzzer::Job::kDefuse && s.target == cell) {
                nearest = nullptr;
                break;
            }
            if ((s.job == Scuzzer::Job::kIdle || s.job == Scuzzer::Job::kPatrol) && apart(s, p.x, p.y) <= within &&
                (!nearest || apart(s, p.x, p.y) < apart(*nearest, p.x, p.y)))
                nearest = &s;
        }
        if (nearest) nearest->job = Scuzzer::Job::kDefuse, nearest->target = cell, nearest->busy = 0;
    }
}

// The exe, 0x40C5D0: everybody around it, the less the farther away, and the rooms by how much of them lies in it.
void World::blast(const PortablePlacement& bomb) {
    const double radius = tuned("BLAST_RADIUS_BOMB", 1300) / kCellUnits;
    const int power = tuned("BLAST_AMT_BOMB", 10);
    const auto part = [&](int x, int y) {
        const double away = std::hypot(way_along(bomb.x, x), y - bomb.y);
        return away >= radius ? 0.0 : (1 - away / radius);
    };
    for (Peep& p : peeps_)
        if (const double f = p.deck == bomb.deck ? part(p.x, p.y) : 0.0; f > 0) hurt(p, power * f * f);
    for (Scuzzer& s : scuzzers_)
        if (const double f = s.deck == bomb.deck ? part(s.x, s.y) : 0.0; f > 0) hit(s, power * f * f);
    for (Room& room : rooms_) {
        if (room.at.deck != bomb.deck || !room.built()) continue;
        int cells = 0;
        for (int y = room.at.y; y < room.at.y + room.size.across; ++y)
            for (int x = room.at.x; x < room.at.x + room.size.along; ++x) cells += part(x, y) > 0;
        if (cells) hit(room, static_cast<double>(power) * cells / (room.size.along * room.size.across));
    }
    blasts_.push_back({bomb.deck, bomb.x, bomb.y, round_});
}

}  // namespace startopia
