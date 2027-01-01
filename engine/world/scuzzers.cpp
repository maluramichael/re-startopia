// What the scuzzers do in a round (docs/engine/simulation.md, "Scuzzers"). A scuzzer takes the job that comes first in
// this order: charge itself, carry a crate, build, repair, dump its rubbish, then sweep up (rubbish and the dead),
// empty a litter bin or stow cargo; among equals the nearest one.
#include <algorithm>
#include <array>
#include <utility>

#include "world/world.h"

namespace startopia {
namespace {

constexpr int kRepairFactor = 4;  // the exe takes FURNITURE_DETERIORATION_FIX_RATE x 4 off a round
// ponytail: the original waits for the end of the animation; these are about as long.
constexpr int kChargeRounds = 18, kCleanRounds = 12, kDumpRounds = 3;

constexpr int kCellUnits = 256;  // of the bulkhead's way in a cell

constexpr int kDeep = kSegmentCellsAcross;

int at(int x, int y) {
    return grid_cell(x, y);
}

// The model looks towards +y; a quarter turn takes it to -x.
int heading_to(int dx, int dy, int before) {
    if (dx) return dx > 0 ? 1536 : 512;
    if (dy) return dy > 0 ? 0 : 1024;
    return before;
}

}  // namespace

// Breadth first over the deck. A blocked cell can be reached, to take a crate, but not walked through, except to get
// out of a room that was placed over a scuzzer. Every walker searches on every step, over up to 8192 cells of a big
// station, so segments, open columns and blocked cells are looked up once per search and not for each side of every
// cell: mission 10 spent about four fifths of its time in here.
World::Ways World::ways(Deck deck, int x, int y) const {
    Ways out{std::vector<int>(kGridCells, -1), std::vector<int>(kGridCells, -1)};
    // Per column of the grid and the one beyond either end: its segment, and whether the deck has that.
    std::array<int, kGridAlong + 2> segment{};
    std::array<bool, kGridAlong + 2> open{};
    const auto column = [](int cx) { return static_cast<size_t>(cx - kGridFirst + 1); };
    for (int cx = kGridFirst - 1; cx <= kGridFirst + kGridAlong; ++cx) {
        segment[column(cx)] = segment_of(cx);
        open[column(cx)] = span(deck).has(segment_of(cx));
    }
    // blocked() of every cell a walk can reach.
    std::vector<char> taken(kGridCells, 0);
    for (const PortablePlacement& p : portables)
        if (p.type != kDeadBody && p.deck == deck) taken[at(p.x, p.y)] = 1;
    for (int cx = kGridFirst; cx < kGridFirst + kGridAlong; ++cx)
        if (open[column(cx)])
            for (int cy = 0; cy < kDeep; ++cy)
                if (room_at(deck, cx, cy)) taken[at(cx, cy)] = 1;
    std::vector<char> inside(kGridCells, 0);  // reached from the start through blocked cells only
    std::vector<int> queue;
    queue.reserve(kGridCells);
    queue.push_back(at(x, y));
    out.steps[queue[0]] = 0;
    inside[queue[0]] = taken[queue[0]] || room_at(deck, x, y);
    for (size_t next = 0; next < queue.size(); ++next) {
        const int from = queue[next], fx = grid_x(from), fy = grid_y(from);
        if (next && !inside[from] && taken[from]) continue;
        constexpr int kSides[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
        for (const auto& side : kSides) {
            const int nx = fx + side[0], ny = fy + side[1], to = at(nx, ny);
            if (!open[column(nx)] || ny < 0 || ny >= kDeep) continue;
            if (segment[column(nx)] != segment[column(fx)] && !passes(deck, fx, nx, ny)) continue;
            if (out.steps[to] >= 0) continue;
            out.steps[to] = out.steps[from] + 1;
            out.previous[to] = from;
            inside[to] = inside[from] && taken[to];
            queue.push_back(to);
        }
    }
    return out;
}

bool World::blocked(Deck deck, int x, int y) const {
    return room_at(deck, x, y) || std::any_of(portables.begin(), portables.end(), [&](const PortablePlacement& p) {
               return p.type != kDeadBody && p.deck == deck && p.x == x && p.y == y;
           });
}

// From one segment into the next only between the leaves of the bulkhead; they clear the cells from the middle outwards
// while they open (the exe, 0x4F9110).
bool World::passes(Deck deck, int x, int to_x, int y) const {
    const int behind = segment_of(std::max(x, to_x));
    if (behind == segment_of(std::min(x, to_x))) return true;
    const int clear = (behind == span(deck).moving ? span(deck).opened : kBulkheadOpen) / kCellUnits;
    return y >= kDeep / 2 - clear && y < kDeep / 2 + clear;
}

bool World::sweepable(const PortablePlacement& p) const {
    return (p.type == "junk" || (p.type == kDeadBody && round_ - p.died >= kDyingRounds)) && round_ >= p.left_alone;
}

bool World::rubbish(Deck deck, int cell) const {
    const auto here = [&](const auto& l) { return l.deck == deck && at(l.x, l.y) == cell; };
    return std::any_of(litter_.begin(), litter_.end(), here) ||
           std::any_of(portables.begin(), portables.end(),
                       [&](const PortablePlacement& p) { return sweepable(p) && here(p); });
}

bool World::charger_ready(Deck deck) const {
    return energy.stored >= data_.number("SCUTTER_CHARGE_COST") &&
           std::any_of(rooms_.begin(), rooms_.end(),
                       [&](const Room& r) { return r.at.deck == deck && r.at.type == "charger" && r.working(); });
}

// The deck other than this one that has a charger at work, -1: none.
int World::charger_elsewhere(Deck here) const {
    for (int d = 0; d <= static_cast<int>(Deck::kBio); ++d)
        if (static_cast<Deck>(d) != here && !locked(static_cast<Deck>(d)) && charger_ready(static_cast<Deck>(d)))
            return d;
    return -1;
}

bool World::full(const Room& bin) const {
    return bin.at.type == "litter_bin" && bin.units > tuned("LITTER_BIN_WORTH_EMPTYING", 3);
}

bool World::low(const Scuzzer& s) const {
    const int full = data_.number("SCUTTER_BATTERY_SIZE");
    return s.battery < full * data_.real("SCUTTER_BATTERY_LOW") ||
           s.condition < full * data_.real("SCUTTER_FIXEDNESS_LOW");
}

// Where the job of a scuzzer is done: the free cells beside a room, the rubbish's cell, the crate or its destination.
std::vector<int> World::beside(const Room& room) const {
    std::vector<int> out;
    const auto add = [&](int x, int y) {
        if (span(room.at.deck).has(segment_of(x)) && y >= 0 && y < kDeep && !blocked(room.at.deck, x, y))
            out.push_back(at(x, y));
    };
    for (int x = room.at.x; x < room.at.x + room.size.along; ++x)
        add(x, room.at.y - 1), add(x, room.at.y + room.size.across);
    for (int y = room.at.y; y < room.at.y + room.size.across; ++y)
        add(room.at.x - 1, y), add(room.at.x + room.size.along, y);
    return out;
}

std::vector<int> World::lift_cells(Deck from, Deck to) const {
    std::vector<int> out;
    const int end = std::min(span(from).end_cell(), span(to).end_cell());
    for (int base = std::max(span(from).first_cell(), span(to).first_cell()); base < end; base += kSegmentCellsAlong)
        for (const Area& lift : kLifts)
            for (int y = lift.y; y < lift.y + lift.across; ++y)
                for (int x = base + lift.x; x < base + lift.x + lift.along; ++x) out.push_back(at(x, y));
    return out;
}

// The exe, 0x423AB0: the deck changes at once, and it comes out of the lift facing back.
int World::ride(Walker& w, Deck to) {
    const int there = approach(w, lift_cells(w.deck, to));
    if (there > 0) {
        w.lift = {w.deck, w.x, w.y, w.heading, round_};
        w.deck = to, w.from_x = w.x, w.from_y = w.y;
        w.heading = (w.heading + 1024) & 2047;
    }
    return there;
}

void World::face(Walker& w, const Room& room) {
    const int dx = (w.x >= room.at.x + room.size.along) ? -1 : (w.x < room.at.x) ? 1 : 0;
    w.heading = heading_to(dx, dx ? 0 : w.y < room.at.y ? 1 : -1, w.heading);
}

int World::approach(Walker& w, const std::vector<int>& goals) {
    const int here = at(w.x, w.y);
    if (std::find(goals.begin(), goals.end(), here) != goals.end()) return 1;
    const Ways from = ways(w.deck, w.x, w.y);
    int goal = -1;
    for (const int cell : goals)
        if (from.steps[cell] >= 0 && (goal < 0 || from.steps[cell] < from.steps[goal])) goal = cell;
    if (goal < 0) return -1;
    while (from.previous[goal] != here) goal = from.previous[goal];
    w.from_x = w.x, w.from_y = w.y;
    w.x = grid_x(goal), w.y = grid_y(goal);
    w.heading = heading_to(w.x - w.from_x, w.y - w.from_y, w.heading);
    w.walked = 0;
    return 0;
}

std::vector<int> World::places(const Scuzzer& s) const {
    std::vector<int> out;
    if (s.job == Scuzzer::Job::kClean) {
        if (rubbish(s.deck, s.target)) out.push_back(s.target);
    } else if (s.job == Scuzzer::Job::kCarry) {
        for (const Order& o : orders_) {
            if (o.number != s.target) continue;
            if (!s.load)
                out.push_back(at(o.x, o.y));
            else  // something may have come to stand there: then it is put down from where the scuzzer is
                out.push_back(free_cell(o.deck, o.to_x, o.to_y) ? at(o.to_x, o.to_y) : at(s.x, s.y));
        }
    } else if (s.job == Scuzzer::Job::kStow) {
        out.push_back(s.load ? gate(rooms_[static_cast<size_t>(s.target)]) : s.target);
    } else if (s.job != Scuzzer::Job::kIdle) {
        return beside(rooms_[static_cast<size_t>(s.target)]);
    }
    return out;
}

// Whether the job is still there to be done.
bool World::wanted(const Scuzzer& s) const {
    switch (s.job) {
        case Scuzzer::Job::kCharge:
            return rooms_[static_cast<size_t>(s.target)].working() && charger_ready(s.deck);
        case Scuzzer::Job::kBuild:
            return !rooms_[static_cast<size_t>(s.target)].built();
        case Scuzzer::Job::kRepair:
            return rooms_[static_cast<size_t>(s.target)].wear > 0;
        case Scuzzer::Job::kDump:
            return rooms_[static_cast<size_t>(s.target)].working();
        case Scuzzer::Job::kClean:
            return rubbish(s.deck, s.target);
        case Scuzzer::Job::kEmpty:
            return full(rooms_[static_cast<size_t>(s.target)]);
        case Scuzzer::Job::kCarry:
            for (const Order& o : orders_)
                if (o.number == s.target)
                    return s.load || std::any_of(portables.begin(), portables.end(), [&](const PortablePlacement& p) {
                               return p.deck == o.deck && p.x == o.x && p.y == o.y;
                           });
            return false;
        case Scuzzer::Job::kStow:
            return s.load || s.busy > 0 ||
                   (stow_hold(s.deck) >= 0 &&
                    std::any_of(portables.begin(), portables.end(), [&](const PortablePlacement& p) {
                        return p.deck == s.deck && at(p.x, p.y) == s.target && stowable(p);
                    }));
        default:
            return false;
    }
}

// Whether a scuzzer may take it to a cargo hold: nobody has just put it down, or wants it somewhere else.
bool World::stowable(const PortablePlacement& p) const {
    return storable(p.type) && round_ >= p.left_alone && round_ - p.landed >= kStowAfter &&
           std::none_of(orders_.begin(), orders_.end(),
                        [&](const Order& o) { return o.deck == p.deck && o.x == p.x && o.y == p.y; });
}

// A cargo hold with a free place, on that deck if there is one, else on any open one: the original's candidates lie on
// every deck, those of another one behind all of its own (the exe, 0x43F2F0, 0x4409D0).
int World::stow_hold(Deck from) const {
    int hold = hold_for(from);
    for (int d = 0; hold < 0 && d < static_cast<int>(Deck::kBio) + 1; ++d)
        if (!locked(static_cast<Deck>(d))) hold = hold_for(static_cast<Deck>(d));
    return hold;
}

bool World::lay_down(Scuzzer& s, int cell) {
    if (!s.load) return false;
    if (!free_cell(s.deck, grid_x(cell), grid_y(cell))) {
        const Ways from = ways(s.deck, s.x, s.y);
        cell = -1;
        for (int c = 0; c < kGridCells; ++c)
            if (from.steps[c] >= 0 && free_cell(s.deck, grid_x(c), grid_y(c)) &&
                (cell < 0 || from.steps[c] < from.steps[cell]))
                cell = c;
        if (cell < 0) return false;
    }
    PortablePlacement crate = std::move(*s.load);
    s.load.reset();
    crate.x = grid_x(cell), crate.y = grid_y(cell);
    portables.push_back(std::move(crate));
    ++revision_;
    return true;
}

void World::choose(Scuzzer& s) {
    const Ways from = ways(s.deck, s.x, s.y);
    const auto taken = [&](Scuzzer::Job job, int target) {
        return std::any_of(scuzzers_.begin(), scuzzers_.end(), [&](const Scuzzer& other) {
            return &other != &s && other.job == job && other.target == target &&
                   (job != Scuzzer::Job::kStow || !other.load);
        });
    };
    int best = -1, nearest = 0;
    Scuzzer::Job job = Scuzzer::Job::kIdle;
    // A candidate of the kind in hand: it wins if there is a way to it and it is the nearest so far.
    const auto offer = [&](Scuzzer::Job kind, int target) {
        const auto tidies = [](Scuzzer::Job j) {
            return j == Scuzzer::Job::kClean || j == Scuzzer::Job::kEmpty || j == Scuzzer::Job::kStow;
        };
        // A kind that comes first has a taker.
        if (job != Scuzzer::Job::kIdle && job != kind && !(tidies(job) && tidies(kind))) return;
        Scuzzer probe = s;
        probe.job = kind, probe.target = target;
        for (const int cell : places(probe)) {
            const int steps = from.steps[cell];
            if (steps >= 0 && (job == Scuzzer::Job::kIdle || steps < nearest)) {
                job = kind, best = target, nearest = steps;
            }
        }
    };

    const int rooms = static_cast<int>(rooms_.size());
    // With a low battery and the chargers on another deck it takes nothing new and goes to them.
    if (low(s) && !s.police && !charger_ready(s.deck) && charger_elsewhere(s.deck) >= 0) {
        s.busy = 0, s.job = Scuzzer::Job::kIdle, s.target = -1;
        return;
    }
    if (low(s) && charger_ready(s.deck))
        for (int i = 0; i < rooms; ++i)
            if (rooms_[i].at.deck == s.deck && rooms_[i].at.type == "charger" && rooms_[i].working())
                offer(Scuzzer::Job::kCharge, i);
    if (s.police) {  // it does nothing else in this list
        s.busy = 0, s.job = job, s.target = best;
        return;
    }
    for (const Order& o : orders_)
        if (o.deck == s.deck && !taken(Scuzzer::Job::kCarry, o.number)) offer(Scuzzer::Job::kCarry, o.number);
    for (int i = 0; i < rooms; ++i)  // any number of scuzzers build one room
        if (rooms_[i].at.deck == s.deck && !rooms_[i].built()) offer(Scuzzer::Job::kBuild, i);
    const int fixit = data_.number("FURNITURE_DETERIORATION_FIXIT");
    for (int i = 0; i < rooms; ++i)
        if (rooms_[i].at.deck == s.deck && rooms_[i].wear >= fixit && !taken(Scuzzer::Job::kRepair, i))
            offer(Scuzzer::Job::kRepair, i);
    std::vector<int> lying;
    const auto lies = [&](Deck deck, int x, int y) {
        if (deck == s.deck && !taken(Scuzzer::Job::kClean, at(x, y))) lying.push_back(at(x, y));
    };
    for (const Litter& l : litter_) lies(l.deck, l.x, l.y);
    for (const PortablePlacement& p : portables)
        if (sweepable(p)) lies(p.deck, p.x, p.y);
    std::vector<int> bins;
    for (int i = 0; i < rooms; ++i)
        if (rooms_[i].at.deck == s.deck && full(rooms_[i]) && !taken(Scuzzer::Job::kEmpty, i)) bins.push_back(i);
    // Only a full scuzzer that has more to fetch goes to the recycler. Without one it cleans on, and what it picks up
    // is lost (the exe, 0x440470).
    if (s.junk >= kMaxJunk && !(lying.empty() && bins.empty()))
        for (int i = 0; i < rooms; ++i)
            if (rooms_[i].at.deck == s.deck && rooms_[i].at.type == "recycler" && rooms_[i].working())
                offer(Scuzzer::Job::kDump, i);
    for (const int cell : lying) offer(Scuzzer::Job::kClean, cell);
    for (const int i : bins) offer(Scuzzer::Job::kEmpty, i);
    if (const int hold = stow_hold(s.deck);
        hold >= 0 && (rooms_[hold].at.deck != s.deck || from.steps[gate(rooms_[hold])] >= 0))
        for (const PortablePlacement& p : portables)
            if (p.deck == s.deck && stowable(p) && !taken(Scuzzer::Job::kStow, at(p.x, p.y)))
                offer(Scuzzer::Job::kStow, at(p.x, p.y));

    if (job != s.job || best != s.target) s.busy = 0;
    s.job = job;
    s.target = best;
}

// One round at the place of the job.
void World::work(Scuzzer& s) {
    switch (s.job) {
        case Scuzzer::Job::kBuild: {
            Room& room = rooms_[static_cast<size_t>(s.target)];
            room.work = std::min(room.work + kWorkPerRound, room.work_needed);
            const int stage = room.built() ? kStageBuilt : room.work * kStageBuilt / room.work_needed;
            if (stage != room.at.stage) room.at.stage = stage, ++revision_;
            if (room.built()) reorder(), s.job = Scuzzer::Job::kIdle;
            return;
        }
        case Scuzzer::Job::kRepair: {
            int& wear = rooms_[static_cast<size_t>(s.target)].wear;
            wear = std::max(0, wear - kRepairFactor * data_.number("FURNITURE_DETERIORATION_FIX_RATE"));
            return;
        }
        case Scuzzer::Job::kClean: {
            if (++s.busy < kCleanRounds) return;
            const auto here = [&](const auto& l) { return l.deck == s.deck && at(l.x, l.y) == s.target; };
            const auto litter = std::find_if(litter_.begin(), litter_.end(), here);
            int worth = kJunkValue;
            if (litter != litter_.end()) {
                litter_.erase(litter);
            } else {
                const auto junk = std::find_if(portables.begin(), portables.end(),
                                               [&](const PortablePlacement& p) { return sweepable(p) && here(p); });
                if (junk->type == kDeadBody || junk->value) worth = recycle_value(*junk);
                forget_orders(*junk);
                portables.erase(junk);
            }
            if (s.junk < kMaxJunk) ++s.junk, s.junk_value += worth;
            ++revision_;
            break;
        }
        case Scuzzer::Job::kEmpty: {
            if (++s.busy < kCleanRounds) return;
            Room& bin = rooms_[static_cast<size_t>(s.target)];
            // All of it at once, more than it can carry too; a full one empties the bin for nothing.
            if (s.junk < kMaxJunk) s.junk += bin.units, s.junk_value += bin.value;
            bin.units = bin.value = 0;
            break;
        }
        case Scuzzer::Job::kDump: {
            if (++s.busy < kDumpRounds) return;
            Room& recycler = rooms_[static_cast<size_t>(s.target)];
            recycler.units += s.junk, recycler.value += s.junk_value;
            s.junk = 0;
            break;
        }
        case Scuzzer::Job::kCharge: {
            if (++s.busy < kChargeRounds) return;
            // The exe takes the price for the battery and again for the repair.
            const int cost = data_.number("SCUTTER_CHARGE_COST"), full = data_.number("SCUTTER_BATTERY_SIZE");
            if (afford(cost)) s.battery = full;
            if (afford(cost)) s.condition = full;
            ++rooms_[static_cast<size_t>(s.target)].uses;
            break;
        }
        case Scuzzer::Job::kCarry: {
            const auto order =
                std::find_if(orders_.begin(), orders_.end(), [&](const Order& o) { return o.number == s.target; });
            if (!s.load) {
                const auto crate = std::find_if(portables.begin(), portables.end(), [&](const PortablePlacement& p) {
                    return p.deck == order->deck && p.x == order->x && p.y == order->y;
                });
                s.load = *crate;
                portables.erase(crate);
                ++revision_;
                return;
            }
            // Onto the nearest free cell if the destination is taken by now.
            if (!lay_down(s, at(order->to_x, order->to_y))) return;
            orders_.erase(order);
            break;
        }
        case Scuzzer::Job::kStow: {
            if (!s.load && !s.busy) {
                const auto crate = std::find_if(portables.begin(), portables.end(), [&](const PortablePlacement& p) {
                    // Not the first on the cell: damaged goods there would stay in its arms, as no hold takes them.
                    return p.deck == s.deck && at(p.x, p.y) == s.target && stowable(p);
                });
                s.load = *crate;
                portables.erase(crate);
                s.target = stow_hold(s.deck);
                ++revision_;
                return;
            }
            // At the barrier (the exe, 0x441AA0): it waits until it is free and open, drives in, puts the crate down
            // where the droid takes it and drives out again.
            const size_t room = static_cast<size_t>(s.target);
            CargoDroid& droid = rooms_[room].droid;
            if (!s.busy) {
                if (!barrier_wanted(room)) s.busy = 1;
                return;
            }
            if (s.busy == 1 && droid.barrier < CargoDroid::kBarrierOpen) return;
            if (++s.busy < kStowDrop) return;
            if (s.busy == kStowDrop) {
                if (!s.load || !store(room, *s.load)) return;  // run() finds it another place
                droid.handed = rooms_[room].at.cargo.back().slot;
                s.load.reset();
                return;
            }
            if (s.busy <= kStowDrop + kStowDrive) return;
            break;
        }
        default:
            return;
    }
    s.job = Scuzzer::Job::kIdle;
}

void World::run(Scuzzer& s) {
    if (round_ % kRoundsPerSecond == 0) {
        s.battery = std::max(0, s.battery - data_.scutter_drain);
        s.condition = std::max(0, s.condition - data_.scutter_wear);
    }
    if (s.walked < kRoundsPerCell) {
        ++s.walked;
        if (s.walked < kRoundsPerCell) return;
    }
    if (appearing(s)) return;
    // An empty scuzzer stays where it is, until the player beams it up and sets it down beside a recharger.
    if (!s.battery) return;
    if (s.police) return police(s);

    if (s.job != Scuzzer::Job::kIdle && !wanted(s)) s.job = Scuzzer::Job::kIdle;
    // Whatever ended its job, a crate still in its arms goes down first: choose() counts on them being empty.
    if (s.job == Scuzzer::Job::kIdle && s.load) {
        s.load->left_alone = round_ + kStowAfter;
        if (!lay_down(s, at(s.x, s.y))) return;
    }
    // A low battery comes before the job in hand, unless that has a crate in its arms.
    if (s.job == Scuzzer::Job::kIdle || (s.job != Scuzzer::Job::kCharge && !s.load && low(s) && charger_ready(s.deck)))
        choose(s);
    if (s.job == Scuzzer::Job::kIdle) {
        const Deck to = deck_with_work(s);
        if (to != s.deck) ride(s, to);
        return;
    }
    if (s.job == Scuzzer::Job::kStow && s.load) {
        if (stow_on(s)) return;
    } else if (s.job == Scuzzer::Job::kStow && s.busy) {
        return work(s);  // on its way out of the barrier
    }
    const int there = approach(s, places(s));
    if (there > 0) {
        // Turned to what it works on.
        if (s.job == Scuzzer::Job::kCharge || s.job == Scuzzer::Job::kBuild || s.job == Scuzzer::Job::kRepair ||
            s.job == Scuzzer::Job::kDump || s.job == Scuzzer::Job::kEmpty || (s.job == Scuzzer::Job::kStow && s.load)) {
            face(s, rooms_[static_cast<size_t>(s.target)]);
        }
        work(s);
    } else if (there < 0) {  // walled in for now
        if (s.job == Scuzzer::Job::kStow && s.load) return set_down(s);
        if (!s.load) s.job = Scuzzer::Job::kIdle;
        // With a crate in its arms there is no other job: it goes down where the scuzzer is.
        for (Order& o : orders_)
            if (s.load && o.number == s.target) o.to_x = s.x, o.to_y = s.y;
    }
}

// Nothing left to do here: up to where something is to be built, repaired or swept, else home.
Deck World::deck_with_work(const Scuzzer& s) const {
    Deck to = Deck::kSub;
    const int fixit = data_.number("FURNITURE_DETERIORATION_FIXIT");
    for (const Room& room : rooms_)
        if (room.at.deck != s.deck && !locked(room.at.deck) && (!room.built() || room.wear >= fixit)) to = room.at.deck;
    for (const Litter& l : litter_)
        if (to == Deck::kSub && l.deck != s.deck && !locked(l.deck)) to = l.deck;
    for (const PortablePlacement& p : portables)
        if (to == Deck::kSub && p.deck != s.deck && !locked(p.deck) && sweepable(p)) to = p.deck;
    for (const Room& room : rooms_)
        if (to == Deck::kSub && room.at.deck != s.deck && !locked(room.at.deck) && full(room)) to = room.at.deck;
    for (const PortablePlacement& p : portables)
        if (to == Deck::kSub && p.deck != s.deck && !locked(p.deck) && stowable(p) && stow_hold(p.deck) >= 0)
            to = p.deck;
    if (low(s) && !charger_ready(s.deck))
        if (const int charger = charger_elsewhere(s.deck); charger >= 0) to = static_cast<Deck>(charger);
    return to;
}

// With a crate for a hold: to another one if that is full or without energy by now, else down with it. The way to a
// hold on another deck leads through the lift; without one the crate is set down again. true: nothing more this round.
bool World::stow_on(Scuzzer& s) {
    const Room& hold = rooms_[static_cast<size_t>(s.target)];
    if (!hold.working() || hold.at.cargo.size() >= kCargoSlots) {
        const int other = stow_hold(s.deck);
        s.busy = 0;
        if (other < 0) {
            set_down(s);
            return true;
        }
        s.target = other;
    }
    const Deck to = rooms_[static_cast<size_t>(s.target)].at.deck;
    if (to == s.deck) return false;
    if (ride(s, to) < 0) set_down(s);
    return true;
}

// The crate in its arms goes down where it stands, to be stowed later; once it is down the job is over.
void World::set_down(Scuzzer& s) {
    if (!s.load) return;
    s.load->left_alone = round_ + kStowAfter;
    if (lay_down(s, at(s.x, s.y))) s.job = Scuzzer::Job::kIdle;
}

void World::use(size_t room) {
    int& wear = rooms_.at(room).wear;
    wear = std::min(kWearMost, wear + data_.number("FURNITURE_DETERIORATION_RATE"));
}

// The exe, 0x46F860.
void World::draw_fault(Room& room) {
    if (room.fault_wait > 0) {
        --room.fault_wait;
    } else if (!room.working()) {
        room.faulty = false, room.fault_wait = 20;
    } else {
        // In percent. No mission file names it, 50 is the exe's own.
        const auto cutoff = static_cast<int>(tuned_real("ROOM_DAMAGE_CUTOFF", 50) * 655.36f);
        room.faulty = room.wear >= cutoff && fault_.next() < room.wear / 2;
        room.fault_wait = 600 + fault_.next(0x3FF);
    }
}

void World::drop_litter(Deck deck, int x, int y) {
    if (!span(deck).has(segment_of(x)) || y < 0 || y >= kDeep || room_at(deck, x, y)) return;
    litter_.push_back({++numbers_, deck, x, y});
    ++revision_;
}

bool World::carry(size_t portable, Deck deck, int x, int y) {
    if (portable >= portables.size() || portables[portable].deck != deck || !free_cell(deck, x, y)) return false;
    const PortablePlacement& p = portables[portable];
    forget_orders(p);  // the newest order counts
    orders_.push_back({++numbers_, deck, p.x, p.y, x, y});
    return true;
}

// The crate is not to be carried from where it stands any more. Who has it in their arms keeps the order.
void World::forget_orders(const PortablePlacement& crate) {
    orders_.erase(std::remove_if(orders_.begin(), orders_.end(),
                                 [&](const Order& o) {
                                     return o.deck == crate.deck && o.x == crate.x && o.y == crate.y &&
                                            std::none_of(scuzzers_.begin(), scuzzers_.end(), [&](const Scuzzer& s) {
                                                return s.load && s.job == Scuzzer::Job::kCarry && s.target == o.number;
                                            });
                                 }),
                  orders_.end());
}

}  // namespace startopia
