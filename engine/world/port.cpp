#include <algorithm>
#include <limits>

#include "world/world.h"

namespace startopia {
namespace {

// 0x4DCE60 draws a ticket from all waiting guests, so a race's chance is its share of the queue.
int ticket(LevelRandom& random, int count) {
    int draw = random.next(1023);
    for (int i = 0; i < 2; ++i) draw = (draw << 10) | random.next(1023);
    return draw % count;
}

}  // namespace

int World::port_queue_standard() const {
    int total = 0;
    for (const Intake& in : intakes_) total += in.waiting;
    return total;
}

// 0x437410: a script guest goes first, in order within its race. Only regular visitors test the race limit.
bool World::take_arrival(int cell) {
    if (!priority_.empty()) {
        const auto& race = priority_[static_cast<size_t>(ticket(chance_, static_cast<int>(priority_.size())))].race;
        const auto next =
            std::find_if(priority_.begin(), priority_.end(), [&](const Guest& g) { return g.race == race; });
        admit(*next, cell);
        priority_.erase(next);
        return true;
    }
    for (int total = port_queue_standard(); total > 0;) {
        int pick = ticket(chance_, total);
        for (Intake& in : intakes_) {
            pick -= in.waiting;
            if (pick >= 0) continue;
            if (peep_count(in.race) >= in.most) {
                total -= in.waiting;
                in.waiting = 0;
                break;
            }
            --in.waiting;
            Guest guest{in.race};
            const int criminals = tuned("PEEP_CRIMINAL_PROBABILITY", 0);
            guest.criminal = criminals > 0 && dice_.next() % 100 < criminals;
            const int ill = tuned("DISEASE_DOCKING_CHANCE", 0);
            if (ill > 0 && chance_.next() % 100 < ill) guest.disease = vermin_disease();
            admit(guest, cell);
            return true;
        }
    }
    return false;
}

void World::arrive() {
    if (round_ % kRoundsPerSecond == 0) {
        for (Intake& in : intakes_) {
            if (in.every <= 0 || peep_count(in.race) >= in.most) continue;
            if (in.wait > 1) {
                --in.wait;
                continue;
            }
            in.wait = in.every;
            if (!ports(Deck::kSub).empty() && port_queue_standard() < std::numeric_limits<int>::max()) ++in.waiting;
        }
    }
    for (Room& port : rooms_) {
        if (port.at.type != "port" || port.at.deck != Deck::kSub) continue;
        if (port.port_wait > 0) {
            --port.port_wait;
            continue;
        }
        if (!port.working() || (priority_.empty() && !port_queue_standard())) continue;
        const auto cells = beside(port);
        if (cells.empty()) continue;
        // assumption: guests step straight onto the deck, so the slots always clear in one round.
        for (size_t slot = 0; slot < 4; ++slot) {
            if (!take_arrival(cells[slot % cells.size()])) break;
            port.port_wait = kPortWait;
        }
    }
}

}  // namespace startopia
