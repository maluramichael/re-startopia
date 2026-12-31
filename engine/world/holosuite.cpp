// The HoloSuite: a guest walks in, the door shuts, a show of its own runs around it, and it pays when it is out
// again. Rules and numbers are those of the original (0x45E7B0 the room, 0x45EE60 a visit).
#include "world/holosuite.h"

#include <algorithm>
#include <numeric>

#include "world/world.h"

namespace startopia {
namespace {

// What the door moves a round, of HoloShow::kDoorOpen: for a guest who comes, and for one who goes.
constexpr int kDoorFast = 4, kDoorSlow = 1;

// How often each race gets to see each film (the exe, 0x784A68), the first row for all others.
struct Taste {
    const char* race;
    std::array<int, kHoloFilms> films;
};
constexpr const char* kFilms[kHoloFilms] = {"bMovie",  "sexy",    "religious",  "SunnyDay", "SpaceBattle",
                                            "Western", "Aquatic", "SilentFilm", "TeamSport"};
// own data: the odds of the show per race, numbers of the game's behaviour, no file of the original
constexpr Taste kTastes[] = {
    {"", {10, 5, 0, 20, 20, 20, 0, 5, 10}},         {"salt_hog", {10, 5, 0, 0, 30, 30, 0, 0, 20}},
    {"grey", {10, 10, 0, 0, 10, 10, 0, 0, 10}},     {"gor", {10, 20, 0, 0, 40, 40, 0, 0, 0}},
    {"targ", {30, 0, 0, 5, 60, 5, 0, 10, 10}},      {"karmarama", {0, 10, 10, 30, 0, 0, 60, 10, 10}},
    {"zedem_monk", {5, 2, 60, 10, 0, 0, 0, 10, 0}}, {"turakken", {40, 0, 0, 5, 30, 0, 0, 10, 0}},
    {"siren", {0, 40, 0, 10, 0, 0, 0, 30, 0}},      {"male_siren", {0, 40, 0, 10, 0, 0, 0, 30, 0}},
    {"gem_slug", {0, 20, 20, 0, 10, 10, 0, 30, 0}}};

int choose_film(const std::string& race, LevelRandom& dice) {
    const Taste* taste = &kTastes[0];
    for (const Taste& t : kTastes)
        if (race == t.race) taste = &t;
    int drawn = dice.next() % std::accumulate(taste->films.begin(), taste->films.end(), 0);
    int film = 0;
    while (drawn >= taste->films[static_cast<size_t>(film)]) drawn -= taste->films[static_cast<size_t>(film++)];
    return film;
}

void move_door(HoloShow& show, int by) {
    const int before = show.door;
    show.door = std::clamp(show.door + by, 0, HoloShow::kDoorOpen);
    show.door_moved = show.door - before;
}

void turn_screens(HoloShow& show) {
    for (HoloScreen& screen : show.screens) {
        if (screen.life) {
            --screen.life, screen.angle = (screen.angle + screen.drift) & 2047;
        } else if (show.timer > HoloShow::kScreenRounds && show.dice.next() % 8 == 0) {
            screen.life = HoloShow::kScreenRounds;
            screen.angle = show.dice.next() & 2047;
            screen.drift = show.dice.next() % 32 - 16;
            screen.high = show.dice.next() & 1;
        }
    }
}

}  // namespace

const char* holo_film(int film) {
    return kFilms[film];
}

void World::run_holosuite(size_t index) {
    Room& room = rooms_[index];
    HoloShow& show = room.holo;
    if (!room.built()) return;
    if (!show.dice.state) show.dice.state = static_cast<uint32_t>(room.at.x * 256 + room.at.y + 1);
    show.door_moved = 0;
    const auto guest = std::find_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        return p.job == Peep::Job::kUse && p.target == static_cast<int>(index);
    });
    const bool visited = guest != peeps_.end();
    const bool busy = show.state != HoloShow::kFree && show.state < HoloShow::kShuts;
    if (busy && !room.working())
        show.state = HoloShow::kBreaksOff;
    else if (busy && !visited)  // beamed away, arrested or frightened off
        show.state = HoloShow::kShuts;
    switch (show.state) {
        case HoloShow::kFree:
            break;
        case HoloShow::kOpens:
            show.timer = HoloShow::kStartRounds;
            move_door(show, kDoorFast);
            break;
        case HoloShow::kStarts:
            if (!show.shut())
                move_door(show, -kDoorFast);
            else if (show.timer-- <= 0) {
                show.state = HoloShow::kRuns, show.timer = HoloShow::kRunRounds, show.screens = {};
                show.film = choose_film(guest->race, show.dice);
            }
            break;
        case HoloShow::kRuns:
            if (show.timer-- <= 0)
                show.state = HoloShow::kEnds, show.timer = HoloShow::kEndRounds;
            else
                turn_screens(show);
            break;
        case HoloShow::kEnds:
            show.timer = std::max(0, show.timer - 1);
            move_door(show, kDoorSlow);
            break;
        case HoloShow::kShuts:
            if (!room.working()) break;
            move_door(show, -kDoorSlow);
            if (show.shut()) show.state = HoloShow::kFree;
            break;
        case HoloShow::kBreaksOff:
            move_door(show, kDoorSlow);
            if (show.door == HoloShow::kDoorOpen) show.state = HoloShow::kShuts;
            break;
    }
}

// Before the door, to the middle, there until the show is over, and back out. busy: 0 before the door, 1 to the way in
// and one more, below 0 on the way out.
void World::watch_show(Peep& p) {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    HoloShow& show = rooms_[static_cast<size_t>(p.target)].holo;
    const int way = std::max(1, walk_in(p));
    const bool off = show.state >= HoloShow::kShuts;  // the power went
    if (p.busy < 0) {
        if (++p.busy < 0) return;
        if (show.state == HoloShow::kEnds) {
            if (!p.resident) pay(p, room, visit_price(room));
            show.state = HoloShow::kShuts;
        }
        p.job = Peep::Job::kIdle;
        return;
    }
    if (p.busy == 0) {
        if (!room.working()) p.job = Peep::Job::kIdle;
        if (show.state == HoloShow::kFree) show.state = HoloShow::kOpens;
        if (show.state == HoloShow::kOpens && show.door == HoloShow::kDoorOpen && room.working()) p.busy = 1;
        return;
    }
    // Who is still on the way in turns round where it is.
    if (off || show.state == HoloShow::kFree) {
        p.busy = -std::min(p.busy, way);
        return;
    }
    if (p.busy <= way) {
        ++p.busy;
        return;
    }
    if (show.state == HoloShow::kOpens) show.state = HoloShow::kStarts;
    if (show.state != HoloShow::kEnds) return;
    change(p, data_.mood("MOOD_INC_HOLOSUITE", p.race));
    p.busy = -way;
}

}  // namespace startopia
