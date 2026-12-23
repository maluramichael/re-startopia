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
