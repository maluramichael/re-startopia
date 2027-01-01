// What makes ill and spreads (docs/engine/people.md, "Contagion and vermin"): chats, in which a disease passes on, how
// a disease shows on the skin, the vermin that come out of rubbish, and the patients that burst.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>

#include "world/world.h"

namespace startopia {
namespace {

// Rounds without anything to do before somebody looks for a chat (the exe, 0x428010).
constexpr int kBored = 100;
// Every so many rounds the skin follows the body (the exe, 0x49DFD0), and after a cure it clears by so much.
constexpr int kSkinRounds = 4, kSkinClears = 4;
// The body from which a disease does not show, and that at which it shows most.
constexpr int kShowsNot = 6000, kShowsMost = 3000;
// What vermin lose of their mind a second where no file says it.
constexpr int kVerminTires = -25;
// assumption: a memau's meal, about its take "eat".
constexpr int kMealRounds = 12;

// 2048 per turn, 0 towards +y.
int heading_of(int dx, int dy) {
    constexpr double kHalf = 1024 / 3.14159265358979;
    return static_cast<int>(std::lround(std::atan2(-dx, dy) * kHalf)) & 2047;
}

}  // namespace

std::string disease_class(int disease) {
    std::string name = disease_name(disease);
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return "disease " + name;
}

Talker* World::talker(int number) {
    if (number > 0) return peep(number);
    for (Vermin& v : vermin_)
        if (v.number == number) return &v;
    return nullptr;
}

// The exe, 0x424720. ponytail: who chats stands still for it; the original also has them step up to each other.
bool World::chats(Talker& t) {
    if (t.partner) {
        const Talker* const other = talker(t.partner);
        if (!other || other->partner != t.number) {
            t.partner = 0;
            return false;
        }
        if (round_ < t.chat) return true;
        part(t);
        return false;
    }
    if (!t.idle) t.idle = round_;
    if (round_ - t.idle < kBored || round_ < t.wait) return false;
    const auto ready = [&](const Talker& o) {
        return o.number != t.number && !o.partner && o.idle && round_ - o.idle >= kBored && round_ >= o.wait &&
               o.deck == t.deck && std::abs(way_along(t.x, o.x)) <= 1 && std::abs(o.y - t.y) <= 1 &&
               room_at(o.deck, o.x, o.y) == room_at(t.deck, t.x, t.y);
    };
    Talker* found = nullptr;
    for (Peep& p : peeps_)
        if (!found && p.job == Peep::Job::kIdle && p.crime >= 0 && !p.spy && ready(p)) found = &p;
    if (t.number > 0)  // vermin have nothing to say to each other
        for (Vermin& v : vermin_)
            if (!found && !v.memau && v.age >= kClimbRounds && !v.diving && ready(v)) found = &v;
    if (!found) return false;
    t.partner = found->number, found->partner = t.number;
    t.chat = found->chat = round_ + (chance_.next() % 120 + 120) / 4;
    const int dx = way_along(t.x, found->x), dy = found->y - t.y;
    t.heading = dx || dy ? heading_of(dx, dy) : t.heading;
    found->heading = (t.heading + 1024) & 2047;
    return true;
}

// The exe, 0x425230: each may have caught something from the other.
void World::part(Talker& t) {
    Talker& other = *talker(t.partner);
    for (Talker* from : {&t, &other}) {
        const Talker& to = from == &t ? other : t;
        from->partner = 0;
        from->wait = round_ + (chance_.next() % 120 + 120) / 4;
        if (to.number < 0) continue;  // vermin do not fall ill
        Peep& victim = *peep(to.number);
        if (from->number < 0) {
            if (chance_.next() % 100 < tuned("DISEASE_VERMIN_CHANCE", 100)) infect(victim, vermin_disease());
        } else if (const int disease = peep(from->number)->disease) {
            if ((chance_.next() & 0xFF) < contagion(disease)) infect(victim, disease);
        }
    }
}

void World::infect(Peep& p, int disease) {
    if (!p.disease) p.disease = disease;
}

int World::contagion(int disease) const {
    const auto found = data_.classes.find(disease_class(disease));
    return found == data_.classes.end() ? 0 : std::clamp(found->second.contagion, 0, 100) * 255 / 100;
}

// The exe, 0x49E410.
int World::vermin_disease() {
    std::array<int, kDiseases> shares{};
    int sum = 0;
    for (int i = 0; i < kDiseases; ++i) {
        const auto found = data_.classes.find(disease_class(i + 1));
        if (found != data_.classes.end())
            sum += shares[static_cast<size_t>(i)] = std::max(0, found->second.vermin_ratio);
    }
    if (!sum) return 0;
    int drawn = chance_.next() % sum, disease = 0;
    while (drawn >= 0) drawn -= shares[static_cast<size_t>(disease++)];
    return disease;
}

void World::fade(Peep& p) {
    if (!p.disease && !p.skin) return;
    if ((round_ + p.number) % kSkinRounds) return;
    if (!p.disease) {
        p.strength -= kSkinClears;
        if (p.strength < 1) p.strength = p.skin = 0;
        return;
    }
    p.skin = p.disease;
    const int body = std::clamp(p.needs[kBody], kShowsMost, kShowsNot);
    const int wanted = (kShowsNot - body) * 255 / (kShowsNot - kShowsMost);
    p.strength = std::max(1, p.strength + (p.strength < wanted) - (p.strength > wanted));
}

void World::burst(const Peep& p) {
    Burst b;
    b.race = p.race, b.disease = p.skin, b.heading = p.heading, b.round = round_;
    b.place = {p.x + 0.5f, p.y + 0.5f};
    b.deck = p.deck;
    if (p.job == Peep::Job::kUse) b.place = inside(p);
    bursts_.push_back(b);
}

void World::add_memau(Deck deck, int x, int y) {
    Vermin v;
    v.memau = true;
    v.number = --vermin_born_;
    v.deck = deck;
    v.x = v.from_x = cell_on_ring(x), v.y = v.from_y = y;
    v.walked = kRoundsPerCell;
    v.age = kClimbRounds;  // it does not come out of the floor
    vermin_.push_back(v);
}

// A memau that is not full yet goes for the nearest litter and eats it (the exe, 0x41D6D0). ponytail: what it does when
// full, infecting somebody, is left out. false: nothing to eat, it strolls like vermin.
bool World::graze(Vermin& v) {
    if (v.eating) return --v.eating, true;
    if (v.eaten >= tuned("MEMAU_TARGET_LEVEL", 15)) return false;
    const auto here = std::find_if(litter_.begin(), litter_.end(),
                                   [&](const Litter& l) { return l.deck == v.deck && l.x == v.x && l.y == v.y; });
    if (here != litter_.end()) {
        litter_.erase(here);
        ++v.eaten, v.eating = kMealRounds, v.target = -1;
        ++revision_;
        return true;
    }
    if (v.target < 0 && round_ % kRoundsPerSecond == 0) {
        int nearest = 0;
        for (const Litter& l : litter_) {
            const int far = std::abs(way_along(v.x, l.x)) + std::abs(l.y - v.y);
            if (l.deck == v.deck && (v.target < 0 || far < nearest)) v.target = grid_cell(l.x, l.y), nearest = far;
        }
    }
    return false;
}

void World::breed() {
    const int most = tuned("VERMIN_PER_SEGMENT_DECK", 25) * segment_decks();
    const auto later = [&](int seconds) { return round_ + (chance_.next() % 64 + seconds) * kRoundsPerSecond; };
    const auto look = [&](auto& rubbish) {
        if (!rubbish.breeds) rubbish.breeds = later(120);
        if (round_ < rubbish.breeds || static_cast<int>(vermin_.size()) >= most) return;
        rubbish.breeds = later(360);
        Vermin v;
        v.number = --vermin_born_;
        v.deck = rubbish.deck;
        v.x = v.from_x = rubbish.x, v.y = v.from_y = rubbish.y;
        v.walked = kRoundsPerCell;
        v.heading = chance_.next() % 2048;
        vermin_.push_back(v);
    };
    for (Litter& l : litter_) look(l);
    for (PortablePlacement& p : portables)
        if (p.type == "junk") look(p);
}

bool World::run(Vermin& v) {
    ++v.age;
    if (v.diving) return ++v.diving <= kDiveRounds;
    if (v.age < kClimbRounds) return true;
    const auto row = [&](const char* block) -> const std::vector<int>* {
        const auto found = data_.moods.find(block);
        if (found == data_.moods.end() || !found->second.count("vermin")) return nullptr;
        return &found->second.at("vermin");
    };
    if (round_ % kRoundsPerSecond == 0 && !v.memau) {
        const std::vector<int>* const tires = row("MOOD_INC_DEFAULT");
        v.mind += tires ? tires->at(0) : kVerminTires;
    }
    if (v.walked < kRoundsPerCell) {
        ++v.walked;
        if (v.walked < kRoundsPerCell) return true;
    }
    if (v.memau) {
        if (graze(v)) return true;
    } else if (chats(v)) {
        return true;
    }
    const std::vector<int>* const leaves = row("CUTOFF_LEAVE");
    if (v.mind < (leaves ? leaves->at(0) : 10)) {
        v.diving = 1;
        return true;
    }
    if (v.target < 0) {
        // It stands until, once a second, one of four chances comes up. Then a spot up to four cells away in each
        // direction, the near ones likelier.
        if (round_ % kRoundsPerSecond || chance_.next() % 4) return true;
        const auto spot = [&](int cell) {
            const int step = chance_.next() % 1024 - chance_.next() % 1024;
            return (cell * 256 + 128 + step + 256 * 4) / 256 - 4;
        };
        const int x = spot(v.x), y = spot(v.y);
        if (span(v.deck).has(segment_of(x)) && y >= 0 && y < kSegmentCellsAcross && !blocked(v.deck, x, y))
            v.target = grid_cell(x, y);
        return true;
    }
    // ponytail: it goes straight at the spot and gives up behind an obstacle; the original finds a way around.
    const int dx = way_along(v.x, grid_x(v.target)), dy = grid_y(v.target) - v.y;
    const int along[2] = {dx ? (dx > 0 ? 1 : -1) : 0, 0}, across[2] = {0, dy ? (dy > 0 ? 1 : -1) : 0};
    const bool wide = std::abs(dx) >= std::abs(dy);
    for (const int* step : {wide ? along : across, wide ? across : along}) {
        const int x = v.x + step[0], y = v.y + step[1];
        if ((!step[0] && !step[1]) || blocked(v.deck, x, y) || !passes(v.deck, v.x, x, y)) continue;
        v.from_x = v.x, v.from_y = v.y, v.x = cell_on_ring(x), v.y = y;
        v.walked = 0, v.heading = heading_of(step[0], step[1]);
        return true;
    }
    v.target = -1;  // there, or something is in the way
    return true;
}

}  // namespace startopia
