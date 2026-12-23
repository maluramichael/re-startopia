// The health charts of a sick bay (docs/architecture.md, "Sick bay and diseases"): their droid flies to the doctor and
// to the patient, and what the treatment costs whom.
#include <algorithm>
#include <cmath>
#include <utility>

#include "world/world.h"

namespace startopia {
namespace {

constexpr int kUnit = 256, kCell = 256;  // of Medidroid::at in a model unit, model units in a cell
// The droid's height at home and beside its doctor (the exe, 0x4786D0 and 0x41A190).
constexpr int kHomeHeight = 384, kAtDoctor = 160, kInFront = 128;
// Its flight (0x49EE90): four steps a round, each a sixteenth of the way left and never more than ten units.
constexpr int kStepsPerRound = 4, kFastest = 10 * kUnit;
// The Grey's takes "callpod" and "typingpod", 9 and 10 frames of 30 a second, in whole rounds.
constexpr int kCallRounds = 2, kTypeRounds = 2;
// What a treatment costs a visitor: no file of the game sets the sick bay's price, so this is the exe's own (0x46C700).
constexpr int kTreatmentPrice = 200;

// true if it has been there since the last round.
bool fly(Medidroid& m) {
    m.before = m.at;
    bool there = true;
    for (int step = 0; step < kStepsPerRound; ++step) {
        std::array<int, 3> way{};
        double square = 0;
        for (size_t i = 0; i < way.size(); ++i) {
            // Counted in whole units, as in the original.
            way[i] = m.towards[i] / kUnit - static_cast<int>(std::floor(m.at[i] / double{kUnit}));
            square += static_cast<double>(way[i]) * way[i];
        }
        const int left = static_cast<int>(std::lround(std::sqrt(square)));
        if (!left) continue;
        there = false;
        const int step_length = std::min(left * 16, kFastest);
        for (size_t i = 0; i < way.size(); ++i) m.at[i] += way[i] * step_length / left;
    }
    if (there) m.at = m.towards;  // less than a unit is left
    return there;
}

}  // namespace

// The radius is the exe's (0x420C40). The height is that of the head in the race's model.
// ponytail: the exe asks the drawn figure (0x5FAAD0), so there it moves with the take.
PeepSize peep_size(const std::string& race) {
    constexpr std::pair<const char*, PeepSize> kSizes[] = {
        {"salt_hog", {145, 61}},    {"grey", {176, 60}},       {"gor", {304, 120}},      {"targ", {138, 100}},
        {"karmarama", {215, 90}},   {"zedem_monk", {220, 91}}, {"turakken", {213, 110}}, {"siren", {226, 120}},
        {"male_siren", {250, 120}}, {"gem_slug", {303, 121}}};
    for (const auto& [name, size] : kSizes)
        if (race == name) return size;
    return {128, 61};  // PEEP_HEIGHT
}

std::array<int, 3> medidroid_home(const Fitting& charts) {
    return {(charts.x * kCell + kCell / 2) * kUnit, (charts.y * kCell + kCell / 2) * kUnit, kHomeHeight * kUnit};
}

// CGrey::Work, 0x41A190, the part of the health charts: the Grey calls the droid down, types at it 6 - skill times,
// then it hovers over the patient's head and works. The patient is let go once the droid is home again.
void World::tend(size_t index) {
    Room& room = rooms_[index];
    const std::vector<Fitting>& pieces = room.at.fittings;
    if (room.medidroids.size() != pieces.size()) {
        room.medidroids.assign(pieces.size(), {});
        for (size_t i = 0; i < pieces.size(); ++i) {
            Medidroid& m = room.medidroids[i];
            m.at = m.before = m.towards = medidroid_home(pieces[i]);
        }
    }
    for (size_t i = 0; i < pieces.size(); ++i) {
        if (pieces[i].type != "health_charts") continue;
        using State = Medidroid::State;
        Medidroid& m = room.medidroids[i];
        const Peep* const doctor = at_piece(static_cast<int>(index), static_cast<int>(i), false);
        const Peep* const lying = at_piece(static_cast<int>(index), static_cast<int>(i), true);
        const auto go = [&](State state) { m.state = state, m.count = 0; };
        const auto over = [&](const Peep& p, int height) {
            const std::array<float, 2> at = inside(p);
            m.towards = {static_cast<int>(at[0] * kCell) * kUnit, static_cast<int>(at[1] * kCell) * kUnit,
                         height * kUnit};
        };
        const bool there = fly(m);
        // Doctor or patient are gone: it breaks off.
        const bool same = lying && lying->number == m.patient;
        if (m.state != State::kHome && m.state != State::kReturns && (!doctor || !same)) {
            m.towards = medidroid_home(pieces[i]), m.patient = -1;
            go(State::kReturns);
            continue;
        }
        switch (m.state) {
            case State::kHome:
                if (!doctor || !lying) {
                    m.count = 0;
                } else if (++m.count >= kCallRounds) {
                    m.patient = lying->number;
                    over(*doctor, kAtDoctor);
                    // Between the Grey and the wall behind the charts.
                    constexpr int kBack[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
                    for (size_t axis = 0; axis < 2; ++axis)
                        m.towards[axis] += kBack[pieces[i].quarter_turns & 3][axis] * kInFront * kUnit;
                    go(State::kCalled);
                }
                break;
            case State::kCalled:
                if (there) go(State::kDiagnosis);
                break;
            case State::kDiagnosis:
                if (++m.count < kTypeRounds * (6 - doctor->talent[0])) break;
                over(*lying, peep_size(lying->race).height);
                go(State::kTreats);
                break;
            case State::kTreats:
                if (++m.count < Medidroid::kTreatRounds) break;
                change(*peep(m.patient), data_.mood("MOOD_INC_CURING", lying->race));
                m.towards = medidroid_home(pieces[i]);
                go(State::kReturns);
                break;
            case State::kReturns:
                if (!there) break;
                go(State::kHome);
                if (same) discharge(*peep(m.patient));
                m.patient = -1;
                break;
        }
    }
}

// CSickBay::UseCrate, 0x47A260: what is in the room, else a crate from the pattern buffer, else its share in energy.
bool World::take_supplies(Room& room) {
    if (room.units > 0) {
        --room.units;
        return true;
    }
    const auto crate = std::find_if(buffer.begin(), buffer.end(),
                                    [](const PortablePlacement& p) { return p.type == "medical_supply_crate"; });
    if (crate != buffer.end()) {
        buffer.erase(crate);
        room.units = kCrateUses - 1;
        return true;
    }
    constexpr int kCost = kCrateWorth / kCrateUses;
    if (!afford(kCost)) return false;
    tag_price(-kCost, room);
    return true;
}

// The exe, 0x4796E0: cured if its body is well enough now, else it comes again. Without supplies it leaves all the
// same, and pays nothing.
void World::discharge(Peep& p) {
    Room& room = rooms_[static_cast<size_t>(p.target)];
    const bool healthy = p.needs[kBody] >= data_.mood("CUTOFF_ILLNESS", p.race)[0];
    if (healthy) {
        if (!p.cured) tally(cured_, p);
        p.cured = true;
        p.disease = 0;
    } else {
        change(p, data_.mood("MOOD_BAD_CURE", p.race));
    }
    if (take_supplies(room) && healthy && !p.resident) pay(p, room, kTreatmentPrice);
    ++room.uses;
    use(static_cast<size_t>(p.target));
    p.job = Peep::Job::kIdle, p.place = -1, p.busy = 0;
}

// The exe, 0x426810 and 0x4A1520: from six tenths of its mood on a visitor adds what is above that as a share of the
// price. ponytail: the player cannot set the prices yet, so a price is never found too dear.
void World::pay(Peep& p, const Room& room, int price) {
    const int tenths = 10 * p.needs[kMind] - 6 * kNeedMost;
    for (const int amount : {price, std::max(0, tenths) * price / (10 * kNeedMost)}) {
        p.money = std::max(-1, p.money - amount);
        energy.stored += amount;
        tag_price(amount, room);
    }
}

}  // namespace startopia
