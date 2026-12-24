// What the player beams up as it stands (docs/architecture.md, "Beaming"): scuzzers, furniture and the dead. The
// original asks every object whether it may (its virtual slot 0x70); a living peep never may.
#include <algorithm>
#include <utility>

#include "world/world.h"

namespace startopia {

// The exe, 0x442940 and 0x4D65E0.
bool World::beam_scuzzer(size_t scuzzer) {
    if (scuzzer >= scuzzers_.size() || buffer.size() >= kBufferSlots) return false;
    Scuzzer& s = scuzzers_[scuzzer];
    if (s.load) {
        s.load->left_alone = round_ + kStowAfter;
        if (!lay_down(s, grid_cell(s.x, s.y))) return false;
        // Somebody else brings the crate where it was to go.
        for (Order& o : orders_)
            if (s.job == Scuzzer::Job::kCarry && o.number == s.target)
                o.x = portables.back().x, o.y = portables.back().y;
    }
    PortablePlacement held{kBeamedScuzzer, s.police ? kPoliceScutter : "1", 0, 0, s.deck, s.heading};
    held.battery = s.battery, held.condition = s.condition;
    held.junk = s.junk, held.value = s.junk_value;
    scuzzers_.erase(scuzzers_.begin() + static_cast<std::ptrdiff_t>(scuzzer));
    buffer.push_back(std::move(held));
    ++revision_;
    return true;
}

// The exe, 0x414CC0: not while somebody uses it.
bool World::beam_piece(size_t room, size_t piece) {
    if (room >= rooms_.size() || buffer.size() >= kBufferSlots) return false;
    Room& r = rooms_[room];
    std::vector<Fitting>& pieces = r.at.fittings;
    if (!room_scalable(r.at.type) || !r.built() || piece >= pieces.size() || pieces[piece].type == "door") return false;
    const int number = static_cast<int>(piece);
    // Whoever is in the room; a convict has its cell from the arrest on.
    const auto inside = [&](const Peep& p) {
        return p.target == static_cast<int>(room) &&
               (p.job == Peep::Job::kUse || (p.job == Peep::Job::kGo && r.at.type == "brig"));
    };
    if (std::any_of(peeps_.begin(), peeps_.end(),
                    [&](const Peep& p) { return inside(p) && (p.place == number || p.came == number); }))
        return false;
    if (piece < r.medidroids.size()) {
        if (r.medidroids[piece].state != Medidroid::State::kHome) return false;
        r.medidroids.erase(r.medidroids.begin() + static_cast<std::ptrdiff_t>(piece));
    }
    // The pieces behind it move up.
    for (Peep& p : peeps_)
        if (inside(p)) p.place -= p.place > number, p.came -= p.came > number;
    buffer.push_back({kBeamedPiece, pieces[piece].type, 0, 0, r.at.deck, (pieces[piece].quarter_turns & 3) * 512});
    pieces.erase(pieces.begin() + static_cast<std::ptrdiff_t>(piece));
    ++revision_;
    return true;
}

namespace {
// Whether the scuzzer's target is a room (charge, build, repair, dump, empty, and a crate in its arms on the way to
// the cargo hold) and not a cell or a number.
bool has_room(const Scuzzer& s) {
    using Job = Scuzzer::Job;
    return s.job == Job::kCharge || s.job == Job::kBuild || s.job == Job::kRepair || s.job == Job::kDump ||
           s.job == Job::kEmpty || (s.job == Job::kStow && s.load);
}
}  // namespace

// The exe, 0x414CC0: furniture goes while nobody uses it. A bench or a lamp is no room in the original, so nobody
// goes there; here one counts that is on its way to the room or has it as the bin to throw a wrapper into.
bool World::beam_free(size_t room) {
    if (room >= rooms_.size() || buffer.size() >= kBufferSlots) return false;
    const Room& r = rooms_[room];
    if (!room_is_furniture(r.at.type)) return false;
    const int number = static_cast<int>(room);
    const auto room_job = [](Peep::Job job) {
        return job == Peep::Job::kGo || job == Peep::Job::kUse || job == Peep::Job::kLeave || job == Peep::Job::kSmash;
    };
    if (std::any_of(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
            return (room_job(p.job) && p.target == number) || (p.wrapper && p.bin == number);
        }))
        return false;
    if (std::any_of(scuzzers_.begin(), scuzzers_.end(),
                    [&](const Scuzzer& s) { return has_room(s) && s.target == number; }))
        return false;
    // assumption: what is in a litter bin is lost with it, as with a room that is torn down.
    buffer.push_back({kBeamedPiece, r.at.type, 0, 0, r.at.deck, (r.at.quarter_turns & 3) * 512});
    erase_room(room);
    return true;
}

bool World::can_stand(const RoomPlacement& at) const {
    if (!room_is_furniture(at.type) || at.x < kGridFirst || at.x >= kRingCells) return false;
    const Footprint f = room_footprint(at);
    if (at.y < 0 || at.y + f.across > kSegmentCellsAcross || at.x + f.along > kRingCells) return false;
    for (int y = at.y; y < at.y + f.across; ++y)
        for (int x = at.x; x < at.x + f.along; ++x)
            if (!free_cell(at.deck, x, y)) return false;
    return true;
}

void World::erase_room(size_t room) {
    const int gone = static_cast<int>(room);
    for (std::vector<int>& deck : cells_)
        for (int& cell : deck) cell = cell == gone ? -1 : cell - (cell > gone);
    rooms_.erase(rooms_.begin() + static_cast<std::ptrdiff_t>(room));
    for (Peep& p : peeps_) {
        if (p.job == Peep::Job::kGo || p.job == Peep::Job::kUse || p.job == Peep::Job::kLeave ||
            p.job == Peep::Job::kSmash)
            p.target -= p.target > gone;
        p.bin -= p.bin > gone;
    }
    for (Scuzzer& s : scuzzers_)
        if (has_room(s)) s.target -= s.target > gone;
    for (Room& r : rooms_) r.arm.collector -= r.arm.collector > gone;
    reorder();
    ++revision_;
}

// assumption: who dies inside a room lies in front of it, where it went in.
void World::lay_out(const Peep& p) {
    PortablePlacement body{kDeadBody, p.race, p.x, p.y, p.deck, p.heading};
    body.number = p.number, body.died = round_, body.skin = p.skin;
    portables.push_back(std::move(body));
    ++revision_;
}

// The exe, 0x426320: one round in 2048, by its number, a body on the floor bursts.
void World::clear_bodies() {
    for (size_t i = portables.size(); i-- > 0;) {
        const PortablePlacement& p = portables[i];
        if (p.type != kDeadBody || round_ - p.died < kDyingRounds || (p.number & 0x7FF) != ((round_ * 0x101) & 0x7FF))
            continue;
        if (p.deck == Deck::kSub) {
            Burst b;
            b.race = p.content, b.disease = p.skin, b.heading = p.angle, b.round = round_;
            b.place = {p.x + 0.5f, p.y + 0.5f};
            bursts_.push_back(b);
        }
        remove_portable(i);
    }
}

}  // namespace startopia
