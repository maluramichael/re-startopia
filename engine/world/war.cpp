// War between the players (docs/engine/fighting.md, "War"): the locks at the bulkheads and what a security scuzzer does
// there, a segment that changes hands, peace, elimination and the intruders that come through a broken bulkhead.
#include <algorithm>

#include "world/mission_run.h"
#include "world/world.h"

namespace startopia {
namespace {

// The free cell of the column x nearest to the middle of the deck, where the bulkhead is.
int before_door(const World& world, Deck deck, int x) {
    constexpr int kMiddle = kSegmentCellsAcross / 2;
    for (int d = 0; d < kMiddle; ++d)
        for (const int y : {kMiddle + d, kMiddle - 1 - d})
            if (world.free_cell(deck, x, y)) return y;
    return kMiddle;
}

// The column of the station beside the bulkhead towards segment n.
int door_column(const Span& own, int n) {
    return cell_on_ring(n < own.first ? own.first_cell() : own.end_cell() - 1);
}

}  // namespace

void World::set_war(const War& war) {
    war_ = war;
    for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio}) {
        Span& own = spans_[static_cast<size_t>(deck)];
        // War locks every door between the two (the exe, Player::DeclareWar 0x4DDC10).
        for (const int n : {own.first - 1, own.end()}) {
            const int other = neighbour(deck, n);
            if (beyond(deck, n) && other >= 0 && war_.at(player_, other)) unlocked_ &= ~(1LL << bulkhead(deck, n));
        }
        const int now = (open_to(deck, own.first - 1) ? 1 : 0) | (open_to(deck, own.end()) ? 2 : 0);
        if (now == own.broken) continue;
        for (size_t side = 0; side < 2; ++side)
            if (now >> side & ~own.broken >> side & 1) own.forced[side] = 0;  // shut until now
        own.broken = now, ++revision_;
    }
}

bool World::open_to(Deck deck, int n) const {
    const int other = neighbour(deck, n);
    if (!beyond(deck, n) || other < 0 || other == player_) return false;
    const long long bit = 1LL << bulkhead(deck, n);
    return war_.breached & bit ||
           (!war_.at(player_, other) && unlocked_ & war_.unlocked[static_cast<size_t>(other)] & bit);
}

// The exe, 0x4FAC80.
std::vector<Lock> World::locks(Deck deck, int n) const {
    if (war_.is_out(player_) || !beyond(deck, n)) return {};
    if (lock_ && lock_->segment == n && lock_->deck == deck) return {Lock::kCancel};
    const int other = neighbour(deck, n);
    if (other < 0) return can_open(deck, n) ? std::vector<Lock>{Lock::kBuy} : std::vector<Lock>{};
    if (other == player_) return {};
    const bool on = may_advance(deck, n);
    if (war_.breached >> bulkhead(deck, n) & 1 && !war_.is_out(other))
        return on ? std::vector<Lock>{Lock::kCapture, Lock::kRelock} : std::vector<Lock>{Lock::kRelock};
    if (!war_.is_out(other) && !war_.at(player_, other))
        return {unlocked_ >> bulkhead(deck, n) & 1 ? Lock::kLock : Lock::kUnlock};
    if (!on) return {};
    if (war_.is_out(other)) return {Lock::kCapture};
    return {Lock::kBreach};
}

bool World::order_lock(int n, Deck deck, Lock what) {
    const std::vector<Lock> offered = locks(deck, n);
    if (what == Lock::kBuy || std::find(offered.begin(), offered.end(), what) == offered.end()) return false;
    if (what == Lock::kUnlock || what == Lock::kLock) {
        unlocked_ ^= 1LL << bulkhead(deck, n);
        ++revision_;
        return true;
    }
    for (Scuzzer& s : scuzzers_)
        if (s.job == Scuzzer::Job::kLock) s.job = Scuzzer::Job::kIdle;
    if (what == Lock::kCancel)
        lock_.reset();
    else
        lock_ = LockOrder{n, deck, what, 0};
    return true;
}

bool World::lock_done() const {
    if (!lock_) return false;
    const int other = neighbour(lock_->deck, lock_->segment);
    return (other >= 0 && war_.is_out(other)) ||
           lock_->worked >= tuned("SCUTTER_FIDDLE_SEG_LOCK_TIME", 120) * kRoundsPerSecond;
}

// The exe, 0x43B2D0 and 0x43A910. ponytail: it works both locks of a bulkhead from its own side.
bool World::work_lock(Scuzzer& s) {
    if (s.job != Scuzzer::Job::kLock) {
        if (!lock_ || lock_done() || locked(lock_->deck) ||
            (s.job != Scuzzer::Job::kIdle && s.job != Scuzzer::Job::kPatrol) ||
            std::any_of(scuzzers_.begin(), scuzzers_.end(),
                        [](const Scuzzer& o) { return o.job == Scuzzer::Job::kLock; }))
            return false;
        s.job = Scuzzer::Job::kLock, s.busy = 0;
    }
    if (!lock_) {
        s.job = Scuzzer::Job::kIdle;
        return false;
    }
    if (s.deck != lock_->deck) {
        if (ride(s, lock_->deck) < 0) s.job = Scuzzer::Job::kIdle;
        return true;
    }
    const Span& own = span(lock_->deck);
    const bool below = lock_->segment < own.first;
    const int x = door_column(own, lock_->segment), y = kSegmentCellsAcross / 2;
    const int there = approach(s, {grid_cell(x, y - 1), grid_cell(x, y), grid_cell(x, y + 1)});
    if (there > 0) {
        s.heading = below ? 512 : 1536;
        ++lock_->worked;
    } else if (there < 0) {
        s.job = Scuzzer::Job::kIdle;
    }
    return true;
}

void World::hand_over(size_t peep, World& to, int x, int y) {
    Peep p = peeps_[peep];
    peeps_.erase(peeps_.begin() + static_cast<std::ptrdiff_t>(peep));
    p.number = ++to.numbers_;
    p.x = p.from_x = cell_on_ring(x), p.y = p.from_y = y;
    p.walked = kRoundsPerCell, p.lift = {};
    p.job = Peep::Job::kIdle;
    p.target = p.place = p.came = p.since = p.detour = p.noticed = -1;
    p.busy = p.stride = p.partner = p.chat = p.idle = p.halted = 0;
    p.patient = p.thieving = false;
    p.marked = {};
    to.peeps_.push_back(std::move(p));
    ++revision_, ++to.revision_;
}

void World::lose_collector() {
    if (std::none_of(rooms_.begin(), rooms_.end(),
                     [](const Room& r) { return r.at.type == "collector" && r.wear < kWearMost; }))
        collector_lost_ = true;
}

// The exe, 0x4F8BD0.
void World::cede(Deck deck, int n, World& to) {
    n = span(deck).number_of(n);
    const int there = to.segment_numbered(first_segment_ + n), dx = (there - n) * kSegmentCellsAlong;
    const int here = segment_on_ring(n);
    const auto in = [&](const auto& it, int x) { return it.deck == deck && segment_of(x) == here; };
    lock_.reset();

    // A room goes with the segment its middle lies in. Collectors and energy nodes stay as they are and a collector
    // takes the energy it holds with it, everything else is switched off (0x4D5520).
    bool collector = false;
    for (size_t i = rooms_.size(); i-- > 0;) {
        if (!in(rooms_[i].at, rooms_[i].at.x + rooms_[i].size.along / 2)) continue;
        const Room old = rooms_[i];
        erase_room(i);
        to.add_room(moved_along(old.at, dx), old.size);
        Room& room = to.rooms_.back();
        room.port_wait = old.port_wait;
        room.at.stage = old.at.stage, room.work = old.work, room.work_needed = old.work_needed;
        room.wear = old.wear, room.faulty = old.faulty, room.fault_wait = old.fault_wait, room.uses = old.uses,
        room.price = old.price, room.units = old.units, room.value = old.value;
        room.studies = old.studies, room.found = old.found, room.sample = old.sample, room.packed = old.packed;
        if (old.at.type == "collector" || old.at.type == "collector_node")
            room.switched_on = old.switched_on, room.power = old.power;
        else
            room.switched_on = false, room.power = 0;
        if (old.at.type == "collector") {
            const int held = std::clamp(energy.stored, 0, collector_holds_);
            energy.take(held), to.energy.take(-held);
            collector = true;
        }
    }
    for (size_t i = portables.size(); i-- > 0;) {
        if (!in(portables[i], portables[i].x)) continue;
        PortablePlacement crate = portables[i];
        remove_portable(i);
        crate.x = cell_on_ring(crate.x + dx);
        to.portables.push_back(std::move(crate));
    }
    for (size_t i = litter_.size(); i-- > 0;) {
        Litter l = litter_[i];
        if (!in(l, l.x)) continue;
        litter_.erase(litter_.begin() + static_cast<std::ptrdiff_t>(i));
        l.number = ++to.numbers_, l.x = cell_on_ring(l.x + dx);
        to.litter_.push_back(l);
    }
    for (size_t i = plants_.size(); i-- > 0;) {
        Plant p = plants_[i];
        if (deck != Deck::kBio || segment_of(p.x) != here) continue;
        plants_.erase(plants_.begin() + static_cast<std::ptrdiff_t>(i));
        p.number = ++to.numbers_, p.x = cell_on_ring(p.x + dx);
        to.plants_.push_back(p);
    }
    for (size_t i = peeps_.size(); i-- > 0;) {
        if (!in(peeps_[i], peeps_[i].x)) continue;
        // Those that came from the taker are at home again; the others belong to nobody.
        const bool theirs = peeps_[i].side && peeps_[i].side == side_for(to.player_);
        hand_over(i, to, peeps_[i].x + dx, peeps_[i].y);
        to.peeps_.back().side = 0, to.peeps_.back().resident = theirs;
    }
    // The droids shut down; what one carried stays.
    for (size_t i = scuzzers_.size(); i-- > 0;) {
        Scuzzer& s = scuzzers_[i];
        if (!in(s, s.x)) continue;
        if (s.load) {
            s.load->x = cell_on_ring(s.x + dx), s.load->y = s.y;
            to.portables.push_back(std::move(*s.load));
        }
        scuzzers_.erase(scuzzers_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    vermin_.erase(std::remove_if(vermin_.begin(), vermin_.end(), [&](const Vermin& v) { return in(v, v.x); }),
                  vermin_.end());
    musters_.erase(std::remove_if(musters_.begin(), musters_.end(), [&](const Muster& m) { return in(m, m.x); }),
                   musters_.end());

    const int script = (first_segment_ + n) & 15;
    const auto d = static_cast<size_t>(deck);
    holders_[d][static_cast<size_t>(script)] = to.holders_[d][static_cast<size_t>(script)] = to.player_ + 1;
    Span &own = spans_[d], &theirs = to.spans_[d];
    if (n == own.first) ++own.first;
    --own.count;
    if (!theirs.count)
        theirs.first = there;
    else if (theirs.number_of(there) != theirs.end())
        --theirs.first;
    ++theirs.count;
    own.opened = theirs.opened = kBulkheadOpen;
    if (collector) lose_collector();
    ++revision_, ++to.revision_;
}

// Just behind the door towards our segment n, as `to` counts.
int World::behind_door(const World& to, Deck deck, int n) const {
    const int there = to.segment_numbered(first_segment_ + n);
    return n < span(deck).first ? (there + 1) * kSegmentCellsAlong - 1 : there * kSegmentCellsAlong;
}

bool World::send_over(int number, World& to, int n) {
    const auto it = std::find_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        return p.number == number && p.resident && !p.side && fights(p);
    });
    if (it == peeps_.end() || !(war_.breached >> bulkhead(it->deck, n) & 1) || neighbour(it->deck, n) != to.player_)
        return false;
    const int x = behind_door(to, it->deck, n);
    hand_over(static_cast<size_t>(it - peeps_.begin()), to, x, before_door(to, it->deck, x));
    Peep& p = to.peeps_.back();
    p.side = to.side_for(player_), p.resident = false;
    // Its lasers are strong near what its side holds.
    int held = 0;
    for (const Span& own : spans_)
        for (int s = own.first; s < own.end(); ++s) held |= 1 << (to.segment_numbered(first_segment_ + s) & 15);
    to.hold(to.side_for(player_), held);
    return true;
}

void World::send_back(World& home) {
    const int side = side_for(home.player_);
    for (size_t i = peeps_.size(); i-- > 0;) {
        if (!side || peeps_[i].side != side) continue;
        // Back onto the deck it is on; where nothing of that is left it has to stay.
        const Span& left = home.span(peeps_[i].deck);
        if (!left.count) continue;
        const int x = left.first_cell() + 1;
        hand_over(i, home, x, before_door(home, peeps_[i].deck, x));
        // Who has nobody to go back to any more stays where the droids stopped, neutral.
        home.peeps_.back().side = 0, home.peeps_.back().resident = !home.war_.is_out(home.player_);
    }
}

void World::come_back(int number, World& home, int n) {
    const auto it = std::find_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) { return p.number == number; });
    if (it == peeps_.end() || !home.span(it->deck).count) return;
    const Deck deck = it->deck;
    const int x = door_column(home.span(deck), n);
    hand_over(static_cast<size_t>(it - peeps_.begin()), home, x, before_door(home, deck, x));
    home.peeps_.back().side = 0, home.peeps_.back().resident = !home.war_.is_out(home.player_);
}

bool World::send_visitor(Deck deck, int n) {
    if (!open_to(deck, n)) return false;
    const int x = door_column(span(deck), n), y = before_door(*this, deck, x);
    Peep* best = nullptr;
    int far = 0;
    for (Peep& p : peeps_) {
        if (p.resident || p.side || p.spy || p.crime || p.patient || p.deck != deck || p.job != Peep::Job::kIdle)
            continue;
        const int away = std::max(std::abs(way_along(x, p.x)), std::abs(p.y - y));
        if (!best || away < far) best = &p, far = away;
    }
    if (!best) return false;
    best->job = Peep::Job::kThrough, best->target = grid_cell(x, y);
    best->busy = 0, best->place = -1, best->since = -1, best->partner = 0;
    return true;
}

void World::turn_back(Deck deck, int n) {
    const int x = door_column(span(deck), n);
    for (Peep& p : peeps_)
        if (!p.resident && !p.side && p.deck == deck && p.job == Peep::Job::kThrough && grid_x(p.target) == x)
            p.job = Peep::Job::kIdle;
}

bool World::let_through(int number, World& to, int n) {
    const auto it = std::find_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) { return p.number == number; });
    if (it == peeps_.end() || it->resident || it->side || !at_door(*it) || !open_to(it->deck, n) ||
        neighbour(it->deck, n) != to.player_ || grid_x(it->target) != door_column(span(it->deck), n))
        return false;
    const Deck deck = it->deck;
    const int x = behind_door(to, deck, n);
    hand_over(static_cast<size_t>(it - peeps_.begin()), to, x, before_door(to, deck, x));
    return true;
}

bool World::at_door(const Peep& p) const {
    if (p.job != Peep::Job::kThrough) return false;
    return std::max(std::abs(way_along(grid_x(p.target), p.x)), std::abs(p.y - grid_y(p.target))) <= 1;
}

bool World::call_over(Deck deck, int n) {
    return call_back(0, deck, n);
}

bool World::call_back(int side, Deck deck, int n) {
    if (!span(deck).count) return false;
    const int x = door_column(span(deck), n), y = before_door(*this, deck, x);
    Peep* best = nullptr;
    int far = 0;
    for (Peep& p : peeps_) {
        // As for a call in the station: from what it does, but not out of a fight, a cell or a sick bay.
        const bool busy = p.job == Peep::Job::kGo || p.job == Peep::Job::kUse;
        const std::string job_room = busy ? rooms_[static_cast<size_t>(p.target)].at.type : std::string();
        if (p.side != side || (!side && !p.resident) || p.deck != deck || !fights(p) || p.spy || p.crime || p.patient ||
            (!busy && p.job != Peep::Job::kIdle && p.job != Peep::Job::kGarden && p.job != Peep::Job::kRomp) ||
            job_room == "brig" || job_room == "sick_bay")
            continue;
        const int away = std::max(std::abs(way_along(x, p.x)), std::abs(p.y - y));
        if (!best || away < far) best = &p, far = away;
    }
    if (!best) return false;
    best->job = Peep::Job::kThrough, best->target = grid_cell(x, y);
    best->busy = 0, best->place = -1, best->since = -1, best->partner = 0;
    return true;
}

void World::stay(int side) {
    for (Peep& p : peeps_)
        if (p.side == side && (side || p.resident) && p.job == Peep::Job::kThrough) p.job = Peep::Job::kIdle;
}

// The exe, 0x4DD840.
void World::shut_down() {
    for (Scuzzer& s : scuzzers_)
        if (s.load) portables.push_back(*s.load), portables.back().x = s.x, portables.back().y = s.y;
    scuzzers_.clear();
    for (Peep& p : peeps_) p.resident = false;
    musters_.clear();
    lock_.reset();
    ++revision_;
}

void MissionRun::declare_war(int other) {
    War& war = lead().war_;
    const int me = player_ - 1;
    if (war.possible && other != me && !war.is_out(me) && !war.is_out(other)) war.set(me, other, War::kFeud);
}

void MissionRun::set_foe(World& world, int other, bool foe) {
    if (other < 1 || other >= static_cast<int>(seats_.size())) return;
    if (foe)
        declare_war(other);
    else
        war_.set(0, other, 0);
    seat(world);
}

void MissionRun::resolve(int player) {
    World& own = *seats_[static_cast<size_t>(player)].world;
    const std::optional<LockOrder>& held = own.lock_order();
    if (!held) return;
    const LockOrder order = *held;
    const int n = order.segment, other = own.neighbour(order.deck, n);
    const long long bit = 1LL << own.bulkhead(order.deck, n);
    own.clear_lock_order();
    if (other < 0 || other == player) return;
    if (order.what == Lock::kBreach && !war_.is_out(other)) {
        war_.breached |= bit;
        war_.set(player, other, War::kFeud);
        return;
    }
    war_.breached &= ~bit;
    if (order.what == Lock::kRelock) return;
    World& from = *seats_[static_cast<size_t>(other)].world;
    const Span& part = from.span(order.deck);
    const int theirs = part.number_of(from.segment_numbered(own.first_segment() + n));
    if (part.has(theirs) && (theirs == part.first || theirs == part.end() - 1)) from.cede(order.deck, theirs, own);
}

void MissionRun::wage(World& world) {
    const int players = static_cast<int>(seats_.size());
    const auto part = [&](int k) -> World& { return *seats_[static_cast<size_t>(k)].world; };
    // The sandbox's switch is the exe's LEVELOPT_DECLARE_WAR (Player::DeclareWar 0x4DDC10).
    war_.possible = !world.tuned("DISABLE_WAR", 0) && (!sandbox() || option("opt_war"));

    // Peace comes by itself.
    if (world.round() % War::kPeaceRounds == 0)
        for (int a = 0; a < players; ++a)
            for (int b = a + 1; b < players; ++b) {
                if (!war_.at(a, b)) continue;
                war_.set(a, b, war_.at(a, b) - 1);
                if (!war_.at(a, b) && a == 0) warn(world, "peaceoncemore");
            }
    // Work at a lock is war, and a broken bulkhead keeps it going.
    for (int k = 0; k < players; ++k) {
        const std::optional<LockOrder>& order = part(k).lock_order();
        if (!order || !order->worked) continue;
        const int other = part(k).neighbour(order->deck, order->segment);
        if (other < 0 || war_.is_out(other)) continue;
        war_.set(k, other, War::kFeud);
        if (other == 0 && order->worked == 1)
            warn(world, order->what == Lock::kBreach ? "segmentbreach" : "segmenttakeover");
    }
    for (int k = 0; k < players; ++k)
        for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
            for (const int n : {part(k).span(deck).first - 1, part(k).span(deck).end()}) {
                const int other = part(k).neighbour(deck, n);
                if (part(k).beyond(deck, n) && other >= 0 && other != k &&
                    war_.breached >> part(k).bulkhead(deck, n) & 1 && war_.at(k, other))
                    war_.set(k, other, War::kFeud);
            }

    for (int k = 0; k < players; ++k)
        if (part(k).lock_done()) resolve(k);
    // Who has lost its last energy collector is out, and so is a computer whose script has said "lose": the rent of
    // mission 9.
    for (int k = 0; k < players; ++k) {
        const bool gave_up = k && seats_[static_cast<size_t>(k)].script->result() == Result::kLost;
        if (war_.is_out(k) || !(part(k).collector_lost() || gave_up)) continue;
        war_.out |= 1 << k;
        for (int i = 0; i < players; ++i) war_.set(k, i, 0);
        part(k).shut_down();
        if (k == 0 && result_ == Result::kRunning) result_ = Result::kLost, result_key_ = "general_lose01";
    }
    seat(world);
    // Intruders go home once no broken bulkhead or no war is left. Who walks to a bulkhead is chosen anew every round.
    std::vector<int> arrived;
    for (const Peep& p : world.peeps())
        if (!p.side && world.at_door(p)) arrived.push_back(p.number);
    world.stay(0);
    for (int k = 1; k < players; ++k) {
        bool way = false;
        for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
            for (const int n : {world.span(deck).first - 1, world.span(deck).end()})
                way |= world.beyond(deck, n) && world.neighbour(deck, n) == k &&
                       war_.breached >> world.bulkhead(deck, n) & 1;
        if (way && war_.at(0, k)) {
            campaign(world, k, arrived);
            continue;
        }
        world.send_back(part(k));
        part(k).send_back(world);
    }
    share(world);
}

// Friends with an open bulkhead share their visitors. ponytail: the exe's visitors pick rooms over all it can walk to;
// here one in ten seconds walks over, as likely as the other side's share of the finished rooms.
void MissionRun::share(World& world) {
    const int players = static_cast<int>(seats_.size());
    const auto rooms = [](const World& of) {
        return static_cast<int>(
            std::count_if(of.rooms().begin(), of.rooms().end(), [](const Room& r) { return r.built(); }));
    };
    for (int k = 0; k < players; ++k)
        for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
            for (const int n : {part(k).span(deck).first - 1, part(k).span(deck).end()}) {
                World& from = part(k);
                const int other = from.neighbour(deck, n);
                if (!from.open_to(deck, n) || war_.at(k, other) || war_.is_out(k) || war_.is_out(other)) {
                    from.turn_back(deck, n);  // else who was on the way stands there for good
                    continue;
                }
                World& to = part(other);
                std::vector<int> there;
                for (const Peep& p : from.peeps())
                    if (from.at_door(p)) there.push_back(p.number);
                for (const int number : there) from.let_through(number, to, n);
                if (world.round() % (10 * World::kRoundsPerSecond)) continue;
                const int theirs = rooms(to), both = theirs + rooms(from);
                if (both && dice_.next() % both < theirs) from.send_visitor(deck, n);
            }
}

// The player's fighters: as many as are called to something in that administrator's part walk up to the broken bulkhead
// and go through, and once nothing there is called any more they walk back.
void MissionRun::campaign(World& world, int other, const std::vector<int>& arrived) {
    World& theirs = part(other);
    const int side = theirs.side_for(0);
    // The bulkheads towards that part, as the player counts segments.
    std::vector<std::pair<Deck, int>> doors;
    for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
        for (const int n : {world.span(deck).first - 1, world.span(deck).end()})
            if (world.beyond(deck, n) && world.neighbour(deck, n) == other &&
                war_.breached >> world.bulkhead(deck, n) & 1)
                doors.emplace_back(deck, n);

    const int wanted = theirs.called(side);
    int there = 0;
    for (const Peep& p : theirs.peeps()) there += p.side == side && fights(p);
    for (const int number : arrived)
        for (const auto& [deck, n] : doors)
            if (there < wanted && world.send_over(number, theirs, n)) {
                ++there;
                break;
            }
    while (there < wanted &&
           std::any_of(
               doors.begin(), doors.end(), [&](const auto& door) { return world.call_over(door.first, door.second); }))
        ++there;

    // Back.
    std::vector<int> home;
    for (const Peep& p : theirs.peeps())
        if (p.side == side && theirs.at_door(p)) home.push_back(p.number);
    theirs.stay(side);
    if (wanted) return;
    for (const auto& [deck, n] : doors) {
        const Span& part_of = theirs.span(deck);
        const int towards_us = n < world.span(deck).first ? part_of.end() : part_of.first - 1;
        for (const int number : home) {
            const Peep* const p = theirs.peep(number);
            if (p && p->deck == deck) theirs.come_back(number, world, n);
        }
        while (theirs.call_back(side, deck, towards_us)) {
        }
    }
}

}  // namespace startopia
