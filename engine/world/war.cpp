// War between the players (docs/architecture.md, "War"): the locks at the bulkheads and what a security scuzzer does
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

}  // namespace

void World::set_war(const War& war) {
    war_ = war;
    for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio}) {
        Span& own = spans_[static_cast<size_t>(deck)];
        const auto broken = [&](int n) {
            const int other = neighbour(deck, n);
            return beyond(deck, n) && other >= 0 && other != player_ && war_.breached >> bulkhead(deck, n) & 1;
        };
        const int now = (broken(own.first - 1) ? 1 : 0) | (broken(own.end()) ? 2 : 0);
        if (now != own.broken) own.broken = now, ++revision_;
    }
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
    if (!on) return {};
    if (war_.is_out(other)) return {Lock::kCapture};
    if (war_.at(player_, other)) return {Lock::kBreach};
    return {};  // ponytail: friends cannot open the doors between them yet
}

bool World::order_lock(int n, Deck deck, Lock what) {
    const std::vector<Lock> offered = locks(deck, n);
    if (what == Lock::kBuy || std::find(offered.begin(), offered.end(), what) == offered.end()) return false;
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
    const int x = below ? own.first_cell() : own.end_cell() - 1, y = kSegmentCellsAcross / 2;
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
    p.x = p.from_x = x, p.y = p.from_y = y;
    p.walked = kRoundsPerCell, p.lift = {};
    p.job = Peep::Job::kIdle;
    p.target = p.place = p.came = p.since = p.bin = p.noticed = -1;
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
    const int there = to.segment_numbered(first_segment_ + n), dx = (there - n) * kSegmentCellsAlong;
    const auto in = [&](const auto& it, int x) { return it.deck == deck && segment_of(x) == n; };
    lock_.reset();

    // A room goes with the segment its middle lies in, and is switched off (0x4D5520).
    bool collector = false;
    for (size_t i = rooms_.size(); i-- > 0;) {
        if (!in(rooms_[i].at, rooms_[i].at.x + rooms_[i].size.along / 2)) continue;
        const Room old = rooms_[i];
        erase_room(i);
        RoomPlacement at = old.at;
        at.x += dx;
        to.add_room(at, old.size);
        Room& room = to.rooms_.back();
        room.at.stage = old.at.stage, room.work = old.work, room.work_needed = old.work_needed;
        room.wear = old.wear, room.uses = old.uses, room.price = old.price, room.units = old.units,
        room.value = old.value;
        room.studies = old.studies, room.found = old.found, room.sample = old.sample, room.packed = old.packed;
        room.switched_on = false, room.power = 0;
        collector |= old.at.type == "collector";
    }
    for (size_t i = portables.size(); i-- > 0;) {
        if (!in(portables[i], portables[i].x)) continue;
        PortablePlacement crate = portables[i];
        remove_portable(i);
        crate.x += dx;
        to.portables.push_back(std::move(crate));
    }
    for (size_t i = litter_.size(); i-- > 0;) {
        Litter l = litter_[i];
        if (!in(l, l.x)) continue;
        litter_.erase(litter_.begin() + static_cast<std::ptrdiff_t>(i));
        l.number = ++to.numbers_, l.x += dx;
        to.litter_.push_back(l);
    }
    for (size_t i = plants_.size(); i-- > 0;) {
        Plant p = plants_[i];
        if (deck != Deck::kBio || segment_of(p.x) != n) continue;
        plants_.erase(plants_.begin() + static_cast<std::ptrdiff_t>(i));
        p.number = ++to.numbers_, p.x += dx;
        to.plants_.push_back(p);
    }
    for (size_t i = peeps_.size(); i-- > 0;) {
        if (!in(peeps_[i], peeps_[i].x)) continue;
        // Those that came from the taker are at home again; the others belong to nobody.
        const bool theirs = peeps_[i].side && peeps_[i].side == to.player_;
        hand_over(i, to, peeps_[i].x + dx, peeps_[i].y);
        to.peeps_.back().side = 0, to.peeps_.back().resident = theirs;
    }
    // The droids shut down; what one carried stays.
    for (size_t i = scuzzers_.size(); i-- > 0;) {
        Scuzzer& s = scuzzers_[i];
        if (!in(s, s.x)) continue;
        if (s.load) {
            s.load->x = s.x + dx, s.load->y = s.y;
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
    theirs.first = std::min(theirs.first, there);
    ++theirs.count;
    own.opened = theirs.opened = kBulkheadOpen;
    if (collector) lose_collector();
    ++revision_, ++to.revision_;
}

bool World::send_over(int number, World& to, int n) {
    const auto it = std::find_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        return p.number == number && p.resident && !p.side && fights(p);
    });
    if (it == peeps_.end() || !(war_.breached >> bulkhead(it->deck, n) & 1) || neighbour(it->deck, n) != to.player_)
        return false;
    const int there = to.segment_numbered(first_segment_ + n);
    // Just behind the door, seen from here.
    const int x = n < span(it->deck).first ? (there + 1) * kSegmentCellsAlong - 1 : there * kSegmentCellsAlong;
    hand_over(static_cast<size_t>(it - peeps_.begin()), to, x, before_door(to, it->deck, x));
    Peep& p = to.peeps_.back();
    p.side = player_, p.resident = false;
    // Its lasers are strong near what its side holds.
    int held = 0;
    for (const Span& own : spans_)
        for (int s = own.first; s < own.end(); ++s) held |= 1 << (to.segment_numbered(first_segment_ + s) & 15);
    to.hold(player_, held);
    return true;
}

void World::send_back(World& home) {
    for (size_t i = peeps_.size(); i-- > 0;) {
        if (!home.player_ || peeps_[i].side != home.player_) continue;
        // Back onto the deck it is on; where nothing of that is left it has to stay.
        const Span& left = home.span(peeps_[i].deck);
        if (!left.count) continue;
        const int x = left.first_cell() + 1;
        hand_over(i, home, x, before_door(home, peeps_[i].deck, x));
        // Who has nobody to go back to any more stays where the droids stopped, neutral.
        home.peeps_.back().side = 0, home.peeps_.back().resident = !home.war_.is_out(home.player_);
    }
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
    const LockOrder order = *own.lock_order();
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
    const int theirs = from.segment_numbered(own.first_segment() + n);
    const Span& part = from.span(order.deck);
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
    // Who has lost its last energy collector is out.
    for (int k = 0; k < players; ++k) {
        if (war_.is_out(k) || !part(k).collector_lost()) continue;
        war_.out |= 1 << k;
        for (int i = 0; i < players; ++i) war_.set(k, i, 0);
        part(k).shut_down();
        if (k == 0 && result_ == Result::kRunning) result_ = Result::kLost, result_key_ = "general_lose01";
    }
    seat(world);
    // Intruders go home once no broken bulkhead or no war is left.
    for (int k = 1; k < players; ++k) {
        bool way = false;
        for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
            for (const int n : {world.span(deck).first - 1, world.span(deck).end()})
                way |= world.beyond(deck, n) && world.neighbour(deck, n) == k &&
                       war_.breached >> world.bulkhead(deck, n) & 1;
        if (!way || !war_.at(0, k)) world.send_back(part(k));
    }
}

}  // namespace startopia
