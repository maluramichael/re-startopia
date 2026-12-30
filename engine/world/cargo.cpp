// Goods that spoil, and the cargo hold that stops it (docs/engine/simulation.md, "Cargo hold").
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "world/world.h"

namespace startopia {
namespace {

constexpr int kUnit = CargoDroid::kUnit, kTurn = 2048 * kUnit;
constexpr int kSpeed = 22;  // units a step of the droid's flight
// Where the droid waits, where it takes a crate that was beamed in and where it takes one from a scuzzer, in the frame
// of the hold's model (the exe, 0x5750F0; the last with CARGO_SCUT_CRATE_OFFSET).
constexpr std::array<int, 3> kHome{0, 0, -768 * kUnit}, kPickUp{46 * kUnit, -122 * kUnit, -328 * kUnit},
    kBarrierSide{-271 * kUnit, -290 * kUnit, -91 * kUnit};
// How far out the crate is when it takes one, and when it has put one away.
constexpr int kReachTake = 240 * kUnit, kReachStart = 8 * kUnit, kReachStow = 150 * kUnit;

// From where the droid puts a crate away: turned round, so far out of its shelf and above it.
std::array<int, 3> before_shelf(int slot) {
    const Vec3 p = cargo_place(slot);
    return {static_cast<int>(std::lround(p.x * kUnit)), static_cast<int>(std::lround((p.y + 342) * kUnit)),
            static_cast<int>(std::lround((p.z - 90.7f) * kUnit))};
}

// Less than so many units away.
bool near(const std::array<int, 3>& a, const std::array<int, 3>& b, int units) {
    double square = 0;
    for (size_t i = 0; i < a.size(); ++i) square += std::pow((a[i] - b[i]) / double{kUnit}, 2);
    return square < units * units;
}

// A round of it: it flies and turns. true once it has arrived.
bool move(CargoDroid& d) {
    bool there = droid_flies(d.at, d.towards, kSpeed);
    for (int step = 0; step < 4; ++step) {
        int way = (d.turn - d.turn_towards) & (kTurn - 1);
        if (way > kTurn / 2) way -= kTurn;
        if (std::abs(way) < 0x80) {
            d.turn = d.turn_towards;
            continue;
        }
        there = false;
        d.turn = (d.turn - std::clamp(way / 16, -0x1000, 0x1000)) & (kTurn - 1);
    }
    return there;
}

}  // namespace

bool droid_flies(std::array<int, 3>& at, const std::array<int, 3>& towards, int fastest) {
    constexpr int kSteps = 4;
    bool there = true;
    for (int step = 0; step < kSteps; ++step) {
        std::array<int, 3> way{};
        double square = 0;
        for (size_t i = 0; i < way.size(); ++i) {
            // Counted in whole units, as in the original.
            way[i] = towards[i] / kUnit - static_cast<int>(std::floor(at[i] / double{kUnit}));
            square += static_cast<double>(way[i]) * way[i];
        }
        const int left = static_cast<int>(std::lround(std::sqrt(square)));
        if (!left) continue;
        there = false;
        const int length = std::min(left * 16, fastest * kUnit);
        for (size_t i = 0; i < way.size(); ++i) at[i] += way[i] * length / left;
    }
    if (there) at = towards;  // less than a unit is left
    return there;
}

Vec3 cargo_place(int slot) {
    // CARGO_OFF_X/Y/Z, CARGO_APART_X/Y, CARGO_LOWER_PUSH and CARGO_SHELF_THICKNESS: the exe's own, no file names them.
    const int column = slot % kCargoColumns, row = slot / kCargoColumns;
    return {-359.3f + 149.6f * static_cast<float>(column), static_cast<float>(11 * row - 570),
            170.7f * static_cast<float>(row) - 873};
}

bool World::storable(const std::string& type) {
    const std::string end = "_crate";
    return type != "damaged_goods_crate" && type.size() > end.size() &&
           type.compare(type.size() - end.size(), end.size(), end) == 0;
}

int World::hold_for(Deck deck) const {
    for (size_t i = 0; i < rooms_.size(); ++i)
        if (rooms_[i].at.type == "cargo_bay" && rooms_[i].at.deck == deck && rooms_[i].working() &&
            rooms_[i].at.cargo.size() < kCargoSlots)
            return static_cast<int>(i);
    return -1;
}

bool World::store(size_t room, const PortablePlacement& crate) {
    if (room >= rooms_.size() || rooms_[room].at.type != "cargo_bay" || !rooms_[room].built() || !storable(crate.type))
        return false;
    std::vector<StoredCrate>& cargo = rooms_[room].at.cargo;
    // A free place by chance (the exe, 0x576640); the droid brings it there.
    const int from = static_cast<int>(shelve_.next() % kCargoSlots);
    for (int i = 0; i < kCargoSlots; ++i) {
        const int slot = (from + i) % kCargoSlots;
        if (std::any_of(cargo.begin(), cargo.end(), [&](const StoredCrate& s) { return s.slot == slot; })) continue;
        cargo.push_back({crate, slot, true});
        ++rooms_[room].uses;
        ++revision_;
        return true;
    }
    return false;
}

bool World::barrier_wanted(size_t room) const {
    return rooms_[room].droid.handed >= 0 || std::any_of(scuzzers_.begin(), scuzzers_.end(), [&](const Scuzzer& s) {
               return s.job == Scuzzer::Job::kStow && s.busy > 0 && s.target == static_cast<int>(room);
           });
}

// The exe, 0x576460 and 0x5752D0.
void World::sort_cargo(size_t room) {
    Room& hold = rooms_[room];
    CargoDroid& d = hold.droid;
    d.before = d.at, d.turn_before = d.turn, d.reach_before = d.reach, d.barrier_before = d.barrier;
    if (!hold.working()) return;
    const int step = barrier_wanted(room) ? CargoDroid::kBarrierStep : -CargoDroid::kBarrierStep;
    d.barrier = std::clamp(d.barrier + step, 0, CargoDroid::kBarrierOpen);
    const auto waiting = [&](int slot) -> StoredCrate* {
        for (StoredCrate& stored : hold.at.cargo)
            if (stored.slot == slot && stored.waiting) return &stored;
        return nullptr;
    };
    if (d.handed >= 0 && !waiting(d.handed)) d.handed = -1;  // the player has beamed it out again

    // With nothing in hand: the crate at the barrier first, else the next place it looks at.
    if (d.state == CargoDroid::State::kRest || d.state == CargoDroid::State::kReturns) {
        int next = d.handed;
        if (next < 0) {
            d.cursor = (d.cursor + 1) % kCargoSlots;
            if (waiting(d.cursor)) next = d.cursor;
        }
        if (next >= 0) {
            d.slot = next, d.state = CargoDroid::State::kFetches, d.reach = d.reach_before = kReachTake;
            d.towards = next == d.handed ? kBarrierSide : kPickUp, d.turn_towards = 0;
        }
    }
    const auto home = [&] {
        d.state = CargoDroid::State::kReturns, d.slot = -1, d.towards = kHome, d.turn_towards = 0;
    };
    switch (d.state) {
        case CargoDroid::State::kRest:
            break;
        case CargoDroid::State::kReturns:
            if (move(d)) d.state = CargoDroid::State::kRest;
            break;
        case CargoDroid::State::kFetches: {
            if (!waiting(d.slot)) {
                home();
                break;
            }
            // Beside the crate it draws it in, half of the way each round.
            if (near(d.at, d.towards, 2)) d.reach = d.reach < 4 * kUnit ? 0 : d.reach / 2;
            if (move(d) && !d.reach) {
                if (d.handed == d.slot) d.handed = -1;
                d.state = CargoDroid::State::kStows, d.reach = d.reach_before = kReachStart;
                d.towards = before_shelf(d.slot), d.turn_towards = kTurn / 2;
            }
            break;
        }
        case CargoDroid::State::kStows: {
            StoredCrate* const crate = waiting(d.slot);
            if (!crate) {
                home();
                break;
            }
            // Before the shelf it pushes it in, half as far again each round.
            if (near(d.at, d.towards, 1)) d.reach = std::min(kReachStow, d.reach + d.reach / 2);
            if (move(d) && d.reach == kReachStow) {
                crate->waiting = false;
                ++revision_;
                home();
            }
            break;
        }
    }
}

bool World::auction(size_t slot) {
    if (slot >= buffer.size()) return false;
    auctions_.push_back({buffer[slot], round_ + tuned("AUCTION_SECONDS", 40) * kRoundsPerSecond});
    buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
    ++revision_;
    return true;
}

// Only other players bid, and there are none yet (computer players come with mission 6): what was offered goes back
// into a cargo hold or the pattern buffer (the exe, 0x573C30 and 0x405260), and waits for room in one of them.
void World::end_auctions() {
    for (auto it = auctions_.begin(); it != auctions_.end();) {
        bool back = false;
        if (round_ >= it->ends) {
            const int hold = hold_for(it->crate.deck);
            back = hold >= 0 && store(static_cast<size_t>(hold), it->crate);
            if (!back && buffer.size() < kBufferSlots) buffer.push_back(it->crate), back = true;
        }
        if (!back) {
            ++it;
            continue;
        }
        it = auctions_.erase(it);
        ++unsold_;
        ++revision_;
    }
}

bool World::take_out(size_t room, int slot) {
    if (room >= rooms_.size() || buffer.size() >= kBufferSlots) return false;
    std::vector<StoredCrate>& cargo = rooms_[room].at.cargo;
    const auto found =
        std::find_if(cargo.begin(), cargo.end(), [&](const StoredCrate& stored) { return stored.slot == slot; });
    if (found == cargo.end()) return false;
    buffer.push_back(found->crate);
    cargo.erase(found);
    ++revision_;
    return true;
}

bool World::use_up(const std::string& type, const std::string& content) {
    for (Room& room : rooms_) {
        std::vector<StoredCrate>& cargo = room.at.cargo;
        const auto found = std::find_if(cargo.begin(), cargo.end(), [&](const StoredCrate& stored) {
            return stored.crate.type == type && (content.empty() || stored.crate.content == content);
        });
        if (found == cargo.end()) continue;
        cargo.erase(found);
        ++revision_;
        return true;
    }
    return false;
}

// Beside the end of its front where the barrier is (the exe, 0x5762E0).
int World::gate(const Room& hold) const {
    return hold.at.y < kSegmentCellsAcross / 2 ? grid_cell(hold.at.x - 1, hold.at.y + 3)
                                               : grid_cell(hold.at.x + hold.size.along, hold.at.y + 2);
}

// The exe, 0x406630 and 0x406730: every CARGO_ROT_TIMER seconds a crate that lies open rots by CARGO_ROT_RATE, and in a
// hold it gets better twice as fast. At 1 it is damaged goods.
bool World::spoil(PortablePlacement& crate, Kept how) {
    if (!storable(crate.type)) return false;
    const int seconds = tuned("CARGO_ROT_TIMER", 10);
    if (!crate.rots) crate.rots = round_ + (decay_.next() % 32 + seconds) * kRoundsPerSecond;
    if (round_ < crate.rots) return false;
    crate.rots = round_ + seconds * kRoundsPerSecond;
    if (how == Kept::kStill) return false;
    const float rate = data_.tuning.count("CARGO_ROT_RATE") ? static_cast<float>(data_.real("CARGO_ROT_RATE")) : 0.02f;
    const int before = rot_look(crate);
    crate.rot = how == Kept::kHold ? std::max(0.0f, crate.rot - 2 * rate) : crate.rot + rate;
    if (crate.rot < 1) return rot_look(crate) != before;
    ruin(crate);
    return true;
}

// The exe, 0x409070.
void World::ruin(PortablePlacement& crate) const {
    crate.value = recycle_value(crate) * tuned("DAMAGED_GOODS_RECYCLE_PERCENTAGE", 25) / 100;
    crate.type = "damaged_goods_crate";
    crate.content.clear();
    crate.rot = 0;
}

void World::spoil() {
    for (PortablePlacement& p : portables) revision_ += spoil(p, Kept::kOpen);
    for (Room& room : rooms_)
        for (StoredCrate& stored : room.at.cargo) revision_ += spoil(stored.crate, Kept::kHold);
    for (PortablePlacement& p : buffer) spoil(p, Kept::kStill);
    for (Scuzzer& s : scuzzers_)
        if (s.load) spoil(*s.load, Kept::kStill);
}

}  // namespace startopia
