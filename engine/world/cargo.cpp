// Goods that spoil, and the cargo hold that stops it (docs/architecture.md, "Cargo hold").
#include <algorithm>
#include <cmath>

#include "world/world.h"

namespace startopia {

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
    // ponytail: from the bottom up; in the original a droid sorts them in at random.
    for (int slot = kCargoSlots - 1; slot >= 0; --slot) {
        if (std::any_of(cargo.begin(), cargo.end(), [&](const StoredCrate& s) { return s.slot == slot; })) continue;
        cargo.push_back({crate, slot});
        ++rooms_[room].uses;
        ++revision_;
        return true;
    }
    return false;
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
