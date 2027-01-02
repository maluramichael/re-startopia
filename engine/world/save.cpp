#include "world/save.h"

#include <cmath>
#include <cstring>
#include <limits>

#include "world/camera.h"
#include "world/mission_run.h"
#include "world/panel.h"
#include "world/world.h"

namespace startopia {
namespace {

constexpr char kMagic[8] = {'R', 'E', 'S', 'T', 'S', 'A', 'V', 'E'};

// FNV-1a: finds a torn or damaged file.
uint32_t checksum(const uint8_t* data, size_t size) {
    uint32_t sum = 0x811C9DC5u;
    for (size_t i = 0; i < size; ++i) sum = (sum ^ data[i]) * 0x01000193u;
    return sum;
}

}  // namespace

Bytes seal_save(SaveHeader header, const Bytes& state) {
    Bytes file(std::begin(kMagic), std::end(kMagic));
    Archive a(file);
    int version = kSaveVersion;
    a(version, header.mission, header.level_seed, header.sandbox.choice, header.sandbox.on);
    file.insert(file.end(), state.begin(), state.end());
    uint32_t sum = checksum(file.data(), file.size());
    a(sum);
    return file;
}

SaveHeader open_save(const Bytes& file, Bytes& state) {
    Reader in(file);
    Archive a(in);
    if (file.size() < sizeof(kMagic) || std::memcmp(in.take(sizeof(kMagic)), kMagic, sizeof(kMagic)) != 0)
        a.fail("not one");
    int version = 0;
    a(version);
    if (version != kSaveVersion) a.fail("of version " + std::to_string(version));
    SaveHeader header;
    a(header.mission, header.level_seed, header.sandbox.choice, header.sandbox.on);
    for (int row = 0; row < kSandboxRows; ++row)
        if (header.sandbox.choice[static_cast<size_t>(row)] >= sandbox_row(row).count) a.fail("of unknown rules");
    const size_t begin = in.pos();
    if (file.size() < begin + sizeof(uint32_t)) a.fail("cut off");
    const size_t end = file.size() - sizeof(uint32_t);
    uint32_t sum = 0;
    std::memcpy(&sum, file.data() + end, sizeof(sum));
    if (sum != checksum(file.data(), end)) a.fail("damaged");
    state.assign(file.begin() + static_cast<std::ptrdiff_t>(begin), file.begin() + static_cast<std::ptrdiff_t>(end));
    return header;
}

static void archive(Archive& a, Vec3& v) {
    a(v.x, v.y, v.z);
}

static void archive(Archive& a, Fitting& f) {
    a(f.type, f.x, f.y, f.quarter_turns);
}

static void archive(Archive& a, PortablePlacement& p) {
    a(p.type, p.content, p.x, p.y, p.deck, p.angle, p.landed, p.left_alone, p.breeds, p.fuse, p.rot, p.rots, p.value,
      p.battery, p.condition, p.junk, p.number, p.died, p.skin);
}

static void archive(Archive& a, StoredCrate& s) {
    a(s.crate, s.slot, s.waiting);
}

static void archive(Archive& a, CargoDroid& d) {
    a(d.state, d.slot, d.handed, d.cursor, d.at, d.before, d.towards, d.turn, d.turn_before, d.turn_towards, d.reach,
      d.reach_before, d.barrier, d.barrier_before);
}

static void archive(Archive& a, Auction& u) {
    a(u.crate, u.ends);
}

static void archive(Archive& a, RoomPlacement& r) {
    a(r.type, r.x, r.y, r.deck, r.quarter_turns, r.along, r.across, r.fittings, r.stage, r.cargo);
}

static void archive(Archive& a, Arm::Door& d) {
    a(d.moving, d.position, d.speed);
}

static void archive(Archive& a, Arm& m) {
    a(m.doors, m.pending, m.shots, m.state, m.count, m.glow, m.angles, m.before, m.towards, m.collector, m.fired);
}

static void archive(Archive& a, Medidroid& m) {
    a(m.state, m.patient, m.count, m.at, m.before, m.towards);
}

static void archive(Archive& a, Product& p) {
    a(p.type, p.content, p.price);
}

static void archive(Archive& a, DiscoBot& b) {
    a(b.at, b.before, b.speed, b.wanted, b.heading, b.turn, b.turns, b.drifts);
}

static void archive(Archive& a, DiscoShow& s) {
    a(s.bots, s.dice.state, s.beat, s.tempo, s.track, s.fresh, s.take, s.pitch, s.rising);
}

static void archive(Archive& a, HoloScreen& s) {
    a(s.angle, s.drift, s.life, s.high);
}

static void archive(Archive& a, HoloShow& s) {
    a(s.state, s.timer, s.door, s.door_moved, s.film, s.screens, s.dice.state);
    if (s.state < HoloShow::kFree || s.state >= HoloShow::kStates) a.fail("a HoloSuite in an unknown state");
    if (s.film < 0 || s.film >= kHoloFilms) a.fail("a HoloSuite with an unknown film");
}

static void archive(Archive& a, Orophux::Wish& w) {
    a(w.place, w.up);
    if (w.place < 0 || w.place >= Orophux::kPlaces) a.fail("an Orophux with a guest at an unknown place");
}

static void archive(Archive& a, Orophux& o) {
    a(o.growth, o.take, o.then, o.last, o.progress, o.before, o.wishes, o.lean, o.lean_before, o.circling, o.circled,
      o.dice.state);
    for (const int take : {o.take, o.then, o.last})
        if (take < 0 || take >= Orophux::kTakes) a.fail("an Orophux in an unknown state");
    if (!(o.growth >= 0 && o.growth <= 1 && o.progress >= 0 && o.progress < 1 && o.before >= -1 && o.before <= 1))
        a.fail("an Orophux out of its take");
    for (const float angle : {o.lean, o.lean_before, o.circling, o.circled})
        if (!std::isfinite(angle)) a.fail("an Orophux that leans nowhere");
    if (o.wishes.size() > Orophux::kPlaces) a.fail("an Orophux with too many guests");
}

static void archive(Archive& a, Casino& c) {
    a(c.angle, c.before, c.drift, c.drift_before, c.speed, c.countdown, c.result, c.shown, c.house, c.dice.state);
    for (const int angle : {c.angle, c.before, c.drift, c.drift_before})
        if (angle < 0 || angle >= Casino::kTurn) a.fail("a casino whose wheel stands nowhere");
    for (const int colour : {c.result, c.shown})
        if (colour < Casino::kNone || colour > Casino::kHouse) a.fail("a casino with an unknown colour");
    if (std::abs(c.speed) > Casino::kTurn || c.countdown < Casino::kRestarts || c.countdown > Casino::kCountFrom ||
        c.house < 0 || c.house > Casino::kPockets)
        a.fail("a casino out of its game");
}

static void archive(Archive& a, Fountain& f) {
    a(f.level, f.before);
    for (const int level : {f.level, f.before})
        if (level < 0 || level > Fountain::kFull) a.fail("a fountain with an impossible level of water");
}

static void archive(Archive& a, RoomDoor& d) {
    a(d.state, d.open, d.before, d.waits, d.outwards, d.asked, d.let_go);
    if (d.state < RoomDoor::kShut || d.state >= RoomDoor::kStates) a.fail("a door in an unknown state");
    for (const int open : {d.open, d.before})
        if (open < 0 || open > 0xFFFF) a.fail("a door open beyond its frame");
}

static void archive(Archive& a, Room& r) {
    a(r.at, r.size.along, r.size.across, r.running_cost, r.switched_on, r.power, r.priority, r.next_second, r.countdown,
      r.work, r.work_needed, r.wear, r.faulty, r.fault_wait, r.uses, r.price, r.units, r.value, r.arm, r.medidroids,
      r.queue, r.labour, r.studies, r.found, r.droid, r.watches, r.roused, r.fired, r.door, r.door_moved, r.door_held,
      r.door_wait, r.closing, r.sample, r.packed, r.marked, r.feeds, r.food, r.shutter, r.disco, r.holo, r.orophux,
      r.casino, r.fountain, r.doors, r.port_wait);
    if (r.port_wait < 0 || r.port_wait > kPortWait) a.fail("invalid port cycle");
}

static void archive(Archive& a, Walker& w) {
    a(w.deck, w.x, w.y, w.from_x, w.from_y, w.walked, w.heading, w.lift.from, w.lift.x, w.lift.y, w.lift.heading,
      w.lift.round);
}

static void archive(Archive& a, Scuzzer& s) {
    archive(a, static_cast<Walker&>(s));
    a(s.number, s.job, s.target, s.busy, s.battery, s.condition, s.load, s.junk, s.junk_value, s.police);
}

static void archive(Archive& a, Talker& t) {
    archive(a, static_cast<Walker&>(t));
    a(t.number, t.idle, t.wait, t.chat, t.partner);
}

static void archive(Archive& a, Vermin& v) {
    archive(a, static_cast<Talker&>(v));
    a(v.mind, v.age, v.diving, v.target, v.memau, v.eaten, v.eating);
}

static void archive(Archive& a, Burst& b) {
    a(b.race, b.disease, b.place, b.heading, b.round, b.deck);
}

static void archive(Archive& a, Blast& b) {
    a(b.deck, b.x, b.y, b.round, b.meteor);
}

static void archive(Archive& a, Peep& p) {
    archive(a, static_cast<Talker&>(p));
    a(p.race, p.resident, p.needs, p.money, p.job, p.target, p.busy, p.since, p.place, p.talent, p.disease, p.transport,
      p.patient, p.cured, p.crime, p.thieving, p.rank, p.learns, p.skin, p.strength, p.wrapper, p.drops_after, p.detour,
      p.came, p.stride, p.spy, p.acts, p.halted, p.own, p.side, p.marked, p.noticed, p.act, p.charge, p.spot,
      p.slapped);
    if (p.act < Peep::kVisits || p.act > Peep::kKneels) a.fail("somebody at an unknown thing in the temple");
}

static void archive(Archive& a, Litter& l) {
    a(l.number, l.deck, l.x, l.y, l.breeds);
}

static void archive(Archive& a, Message& m) {
    a(m.number, m.keys, m.choice, m.trade, m.sticky, m.id, m.hidden, m.expires, m.answer, m.after);
}

static void archive(Archive& a, Tutorial& t) {
    a(t.key, t.variable, t.value, t.wait, t.what, t.number);
}

static void archive(Archive& a, Goods& g) {
    a(g.type, g.content, g.price, g.stock, g.offer, g.wanted, g.bought);
}

static void archive(Archive& a, Counter& c) {
    a(c.name, c.index);
}

static void archive(Archive& a, Trade& t) {
    a(t.goods, t.cash, t.departs, t.open, t.merchant);
}

// Not in it: data_, node_spend_, node_seconds_ and first_segment_ come from the game's files, cells_ from the rooms,
// collector_holds_ and research_halves_ from the mission start.
void World::archive(Archive& a) {
    a(energy.earned, energy.spent, balance_.earned, balance_.spent, droid_numbers_);
    a(energy.stored, energy.available, energy.demand, energy.supply, portables, buffer);
    a(locked_, techs_, studied_, discoveries_, study_.state, cured_, deaths_, arrived_, departed_, rooms_, scuzzers_,
      peeps_, litter_, numbers_, dice_.state, vermin_, vermin_born_, bursts_, chance_.state, rehabs_, escapes_, blasts_,
      watch_.state, decay_.state, quake_.round, quake_.segment, quake_.deck, fright_, fall_.state, shelve_.state,
      auctions_, unsold_);
    a.list(showers_, [&](Shower& s) {
        a(s.deck, s.segment, s.left);
        a.list(s.falling, [&](Meteor& m) { a(m.x, m.y, m.distance); });
    });
    int waiting = 0;
    a.list(
        intakes_,
        [&](Intake& i) {
            a(i.race, i.every, i.most, i.wait, i.waiting);
            if (i.waiting < 0 || i.waiting > std::numeric_limits<int>::max() - waiting) a.fail("invalid port queue");
            waiting += i.waiting;
        },
        20);
    a.list(
        priority_,
        [&](Guest& g) {
            a(g.race, g.resident, g.talent, g.needs, g.disease, g.transport, g.side, g.criminal, g.convict, g.spy);
            if (g.disease < 0 || g.disease > kDiseases || g.spy < Peep::kNoSpy || g.spy > Peep::kSaboteur ||
                g.side < 0 || g.side >= kStationSides)
                a.fail("invalid guest in port queue");
            for (int talent : g.talent)
                if (talent < -1 || talent > 5) a.fail("invalid talent in port queue");
        },
        71);
    a.list(orders_, [&](Order& o) { a(o.number, o.deck, o.x, o.y, o.to_x, o.to_y); });
    a.list(price_tags_, [&](PriceTag& t) { a(t.amount, t.x, t.y, t.round, t.lift, t.deck); });
    a(revision_, served_, round_, offered_, holders_);
    for (Span& s : spans_) a(s.first, s.count, s.moving, s.opened, s.broken, s.forced);
    a(sow_.state, fight_.state, fault_.state, muster_numbers_, held_);
    a(war_.feud, war_.breached, war_.out, war_.possible, collector_lost_, unlocked_);
    bool locking = lock_.has_value();
    LockOrder order = lock_.value_or(LockOrder{});
    a(locking, order.segment, order.deck, order.what, order.worked);
    lock_ = locking ? std::optional<LockOrder>(order) : std::nullopt;
    a.list(musters_, [&](Muster& m) { a(m.number, m.side, m.deck, m.x, m.y, m.marks); });
    a.list(plants_, [&](Plant& p) {
        a(p.number, p.type, p.x, p.y, p.heading, p.size, p.before, p.full, p.state, p.harvest);
        if (p.type < 0 || p.type >= kPlantTypes) a.fail("an unknown plant");
    });
    a(temple_.stones, temple_.removing, temple_.height, temple_.state, temple_.progress, temple_.descent, temple_.wrath,
      temple_.wrath_height, temple_.wrath_at, ascensions_, converted_);
    land_.archive(a);
    if (!a.loading()) return;
    crate_shows_.clear();  // only for the picture, not in the file
    for (auto& deck : cells_) deck.assign(deck.size(), -1);
    for (size_t i = 0; i < rooms_.size(); ++i) {
        const Room& r = rooms_[i];
        if (r.at.deck < Deck::kSub || r.at.deck > Deck::kBio || r.at.x != cell_on_ring(r.at.x) || r.at.y < 0 ||
            r.at.y + r.size.across > kSegmentCellsAcross)
            a.fail("a room outside the deck");
        for (int y = r.at.y; y < r.at.y + r.size.across; ++y)
            for (int x = r.at.x; x < r.at.x + r.size.along; ++x)
                cells_[static_cast<size_t>(r.at.deck)]
                      [static_cast<size_t>(y * kRingCells + (x + kRingCells) % kRingCells)] = static_cast<int>(i);
    }
}

// The script itself is read from the game's files; of its blocks only whether they are switched off.
void MissionRun::archive(Archive& a) {
    int blocks = static_cast<int>(blocks_.size());
    a(blocks);
    if (blocks != static_cast<int>(blocks_.size())) a.fail("of another mission script");
    for (Block& block : blocks_) a(block.disabled);
    a(variables_, arrivals_, messages_, trade_, camera_, result_, result_key_, numbers_, counters_, dice_.state,
      market_.state, tutorial_, cursor_, final_score_, war_.feud, war_.breached, war_.out, war_.possible);
    int others = static_cast<int>(opponents_.size());
    a(others);
    if (others != static_cast<int>(opponents_.size())) a.fail("with other opponents");
    for (const auto& other : opponents_) {
        other->station_->archive(a);
        other->archive(a);
        other->computer_->archive(a);
    }
}

void MissionPanel::archive(Archive& a) {
    a(listed_, spoken_, since_, typed_, scrolled_, end_shown_, end_dismissed_, won_);
}

void Camera::archive(Archive& a) {
    a(position, yaw, pitch, yaw_part, pitch_part, max_y, max_height, min_x, max_x, velocity_, yaw_rate_, pitch_rate_);
    bool gliding = target_.has_value();
    Target to = target_.value_or(Target{});
    a(gliding, to.position, to.yaw, to.pitch);
    target_ = gliding ? std::optional<Target>(to) : std::nullopt;
}

}  // namespace startopia
