// Combat (docs/engine/fighting.md, "Combat"): what the fighters of a side are set on, muster points, and who goes
// where.
#include <algorithm>
#include <cmath>

#include "world/world.h"

namespace startopia {
namespace {

// The exe, 0x4AA3E0: another deck counts as 1000 of the model's units on the way, about four cells.
constexpr int kOtherDeck = 4;

int reach(const Peep& p, Deck deck, int x, int y) {
    return std::max(std::abs(way_along(x, p.x)), std::abs(p.y - y)) + (p.deck == deck ? 0 : kOtherDeck);
}

// Something fighters of a side are called to.
struct Aim {
    Peep::Job job;  // kAttack a peep, kSmash a room, kMuster
    int target;     // as Peep::target
    int side, wanted;
    Deck deck;
    int x, y;
};

bool engaged(const Peep& p, const Aim& aim) {
    return p.side == aim.side && p.job == aim.job && p.target == aim.target;
}

}  // namespace

bool fights(const Peep& p) {
    return p.race == "salt_hog" || p.race == "grey" || p.race == "gor" || p.race == "targ";
}

bool targetable(const Peep& p) {
    return p.side || p.spy;
}

// The exe, 0x4A60E0: a click more on a full target takes one from another target of that side, by chance.
void World::call(int& marked, int side, int by) {
    if (by > 0 && marked >= kMarkMost) {
        const size_t s = static_cast<size_t>(side);
        std::vector<int*> others;
        for (Peep& p : peeps_)
            if (&p.marked[s] != &marked && p.marked[s]) others.push_back(&p.marked[s]);
        for (Room& r : rooms_)
            if (&r.marked[s] != &marked && r.marked[s]) others.push_back(&r.marked[s]);
        for (Muster& m : musters_)
            if (&m.marks != &marked && m.side == side && m.marks) others.push_back(&m.marks);
        if (!others.empty()) --*others[static_cast<size_t>(fight_.next()) % others.size()];
        return;
    }
    marked = std::clamp(marked + by, 0, kMarkMost);
}

// Who is one too many on it now goes, the farthest first.
void World::recall(int side, Peep::Job job, int target, int wanted, Deck deck, int x, int y) {
    const Aim aim{job, target, side, wanted, deck, x, y};
    for (;;) {
        Peep* farthest = nullptr;
        int count = 0;
        for (Peep& p : peeps_)
            if (engaged(p, aim)) {
                ++count;
                if (!farthest || reach(p, deck, x, y) > reach(*farthest, deck, x, y)) farthest = &p;
            }
        if (count <= wanted) return;
        farthest->job = Peep::Job::kIdle, farthest->busy = 0;
    }
}

void World::mark_peep(int number, int side, int by) {
    Peep* const p = peep(number);
    if (!p || (p->side == side && !p->spy)) return;  // an agent is nobody's own
    int& marked = p->marked[static_cast<size_t>(side)];
    call(marked, side, by);
    if (by < 0) recall(side, Peep::Job::kAttack, number, marked, p->deck, p->x, p->y);
    command();
}

void World::mark_room(size_t room, int side, int by) {
    Room& r = rooms_[room];
    int& marked = r.marked[static_cast<size_t>(side)];
    call(marked, side, by);
    if (by < 0) recall(side, Peep::Job::kSmash, static_cast<int>(room), marked, r.at.deck, r.at.x, r.at.y);
    command();
}

void World::mark_muster(int number, int by) {
    const auto m = std::find_if(musters_.begin(), musters_.end(), [&](const Muster& o) { return o.number == number; });
    if (m == musters_.end()) return;
    const bool empty = by < 0 && m->marks <= 1;
    call(m->marks, m->side, by);
    if (by < 0) recall(m->side, Peep::Job::kMuster, number, m->marks, m->deck, m->x, m->y);
    if (empty) musters_.erase(m);
    command();
}

int World::called(int side) const {
    const size_t s = static_cast<size_t>(side);
    int out = 0;
    for (const Peep& p : peeps_)
        if (p.side != side || p.spy) out += p.marked[s];
    for (const Room& r : rooms_)
        if (r.built() && r.wear < kWearMost) out += r.marked[s];
    for (const Muster& m : musters_)
        if (m.side == side) out += m.marks;
    return out;
}

// The exe, 0x41FB50: any number of them, one a cell.
int World::place_muster(int side, Deck deck, int x, int y) {
    if (!span(deck).has(segment_of(x)) || y < 0 || y >= kSegmentCellsAcross || blocked(deck, x, y)) return 0;
    x = cell_on_ring(x);
    for (const Muster& m : musters_)
        if (m.side == side && m.deck == deck && m.x == x && m.y == y) return 0;
    musters_.push_back({++muster_numbers_, side, deck, x, y, 0});
    ++revision_;
    return muster_numbers_;
}

// The exe, 0x4AA070: a target is to have as many fighters as it has been given calls; the nearest of those that are
// free go. assumption: somebody on a target with fewer calls is taken off it for one with more, the original does so
// now and then when the new one is much nearer.
void World::command() {
    std::vector<Aim> aims;
    for (int side = 0; side < kStationSides; ++side) {
        const size_t s = static_cast<size_t>(side);
        for (const Peep& p : peeps_)
            if (p.marked[s] && (p.side != side || p.spy) && !hidden(*this, p))
                aims.push_back({Peep::Job::kAttack, p.number, side, p.marked[s], p.deck, p.x, p.y});
        for (size_t i = 0; i < rooms_.size(); ++i) {
            const Room& r = rooms_[i];
            if (r.marked[s] && r.built() && r.wear < kWearMost)
                aims.push_back({Peep::Job::kSmash, static_cast<int>(i), side, r.marked[s], r.at.deck,
                                r.at.x + r.size.along / 2, r.at.y + r.size.across / 2});
        }
    }
    for (const Muster& m : musters_)
        if (m.marks) aims.push_back({Peep::Job::kMuster, m.number, m.side, m.marks, m.deck, m.x, m.y});
    std::stable_sort(aims.begin(), aims.end(), [](const Aim& a, const Aim& b) { return a.wanted > b.wanted; });

    // The calls of the aim it is on, 0: it is free or only shoots back.
    const auto bound = [&](const Peep& p) {
        for (const Aim& aim : aims)
            if (engaged(p, aim)) return aim.wanted;
        return 0;
    };
    const auto sendable = [&](const Peep& p, int side) {
        if (p.side != side || (!side && !p.resident) || !fights(p) || p.spy || p.crime || p.patient) return false;
        switch (p.job) {
            case Peep::Job::kIdle:
            case Peep::Job::kGarden:
            case Peep::Job::kRomp:
            case Peep::Job::kAttack:
            case Peep::Job::kSmash:
            case Peep::Job::kMuster:
            case Peep::Job::kThrough:
                return true;
            case Peep::Job::kGo:
            case Peep::Job::kUse:
                return rooms_[static_cast<size_t>(p.target)].at.type != "brig" &&
                       rooms_[static_cast<size_t>(p.target)].at.type != "sick_bay";
            default:
                return false;
        }
    };
    for (const Aim& aim : aims) {
        int has = static_cast<int>(
            std::count_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) { return engaged(p, aim); }));
        for (; has < aim.wanted; ++has) {
            Peep* best = nullptr;
            int score = 0;
            for (Peep& p : peeps_) {
                if (!sendable(p, aim.side) || engaged(p, aim)) continue;
                const int calls = bound(p);
                if (calls >= aim.wanted) continue;
                const int s = (calls ? 100000 : 0) + reach(p, aim.deck, aim.x, aim.y);
                if (!best || s < score) best = &p, score = s;
            }
            if (!best) break;
            best->job = aim.job, best->target = aim.target;
            best->busy = 0, best->place = -1, best->since = -1, best->partner = 0;
            best->patient = best->thieving = false;
        }
    }
}

// The exe, 0x4A7BC0 and 0x40E960: no shot goes through a wall. Here every room but a bench, a lamp or a bin is a wall
// all round; the rooms the two ends stand in are not.
// ponytail: peeps in the way do not block, the original also stops at the first one that is not of the shooter's side.
bool World::line_of_fire(Deck deck, int x0, int y0, int x1, int y1) const {
    const Room* const from = room_at(deck, x0, y0);
    const Room* const to = room_at(deck, x1, y1);
    x1 = x0 + way_along(x0, x1);
    const int steps = 2 * std::max(std::abs(x1 - x0), std::abs(y1 - y0));  // half a cell each
    for (int i = 1, x = x0; i <= steps; ++i) {
        const double part = static_cast<double>(i) / steps;
        const int nx = static_cast<int>(std::floor(x0 + (x1 - x0) * part + 0.5));
        const int ny = static_cast<int>(std::floor(y0 + (y1 - y0) * part + 0.5));
        if (nx != x && !passes(deck, x, nx, ny)) return false;
        x = nx;
        const Room* const room = room_at(deck, nx, ny);
        if (room && room != from && room != to && !room_is_furniture(room->at.type)) return false;
    }
    return true;
}

bool World::march(Peep& p) {
    const auto m =
        std::find_if(musters_.begin(), musters_.end(), [&](const Muster& o) { return o.number == p.target; });
    if (m == musters_.end()) return false;
    if (p.deck != m->deck) return ride(p, m->deck) >= 0;
    if (std::max(std::abs(way_along(m->x, p.x)), std::abs(p.y - m->y)) <= 1) return true;
    return approach(p, {grid_cell(m->x, m->y)}) >= 0;
}

}  // namespace startopia
