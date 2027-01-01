// The Star Temple of the bio deck (docs/mechanik.md, "Star Temple"): hired zedem monks build it, put up its twelve
// stones and bless who prays there; some of those become penitents, and twelve of them on twelve stones ascend. The
// rules and numbers are those of the original (0x41E830 the monk, 0x47B940 the temple, 0x47CB20 a visitor).
#include <algorithm>
#include <cmath>

#include "world/world.h"

namespace startopia {
namespace {

constexpr int kUnit = 256;  // of a spot in the temple, per cell
constexpr int kStoneRadius = 1200, kKneelRadius = 900;
constexpr int kAllStones = (1 << kTempleStones) - 1;
constexpr int kMonksOnDuty = 12, kMonksMost = 23;
// The ritual and a monk's gesture. assumption: the original waits for the animation, here a fixed time.
constexpr int kRitualRounds = 18, kGestureRounds = 18;
// Of a visitor's prayer: who is waiting for a monk, and who has his blessing.
constexpr int kAwaits = 100, kBlessed = 101;

bool hired_monk(const Peep& p) {
    return p.race == "zedem_monk" && p.resident && !p.side;
}

// How long it takes to walk inside the temple from the one spot to the other.
int rounds_of(const Peep& p) {
    const float dx = static_cast<float>(p.spot[2] - p.spot[0]), dy = static_cast<float>(p.spot[3] - p.spot[1]);
    return static_cast<int>(std::lround(std::sqrt(dx * dx + dy * dy) / kUnit * World::kRoundsPerCell));
}

// Looking from where it is to go towards the spot.
void turn_to(Peep& p, std::array<int, 2> spot, int x, int y) {
    const float dx = static_cast<float>(spot[0] - x), dy = static_cast<float>(spot[1] - y);
    // The model looks towards +y; a quarter turn takes it to -x.
    if (dx != 0 || dy != 0) p.heading = static_cast<int>(std::lround(std::atan2(-dx, dy) * 1024 / 3.14159265f)) & 2047;
}

void turn_to(Peep& p, std::array<int, 2> spot) {
    turn_to(p, spot, p.spot[2], p.spot[3]);
}

void step_to(Peep& p, std::array<int, 2> to) {
    const int way = rounds_of(p);
    for (size_t i = 0; i < 2; ++i) {
        const int from = p.spot[i], end = p.spot[i + 2];
        p.spot[i] = p.stride >= way ? end : from + (end - from) * p.stride / way;
        p.spot[i + 2] = to[i];
    }
    p.stride = 0;
    turn_to(p, to, p.spot[0], p.spot[1]);
}

}  // namespace

// A spot around the middle of a temple, the angle in 1024 a turn from +x towards +y.
std::array<int, 2> temple_spot(const Room& temple, float angle, int radius) {
    const float turned = angle * 3.14159265f / 512;
    return {(temple.at.x + temple.size.along / 2) * kUnit +
                static_cast<int>(std::lround(std::cos(turned) * static_cast<float>(radius))),
            (temple.at.y + temple.size.across / 2) * kUnit +
                static_cast<int>(std::lround(std::sin(turned) * static_cast<float>(radius)))};
}

// Where stone n stands, the mesh "temple(n+1)" of the model.
float temple_stone_angle(int stone) {
    return 768 + static_cast<float>(stone + 1) * 1024 / kTempleStones;
}

std::array<float, 2> temple_position(const Peep& p, float more) {
    const int way = rounds_of(p);
    const float done = p.stride >= way ? 1.0f : (static_cast<float>(p.stride) + more) / static_cast<float>(way);
    return {(static_cast<float>(p.spot[0]) + static_cast<float>(p.spot[2] - p.spot[0]) * done) / kUnit,
            (static_cast<float>(p.spot[1]) + static_cast<float>(p.spot[3] - p.spot[1]) * done) / kUnit};
}

bool temple_walks(const Peep& p) {
    return p.stride < rounds_of(p);
}

// Hired monks, and a visiting one that is at a crime: its blessing is a curse (the exe, 0x428010).
bool temple_works(const Peep& p) {
    return p.race == "zedem_monk" && !p.side && (p.resident || p.thieving);
}

int World::temple_room() const {
    for (size_t i = 0; i < rooms_.size(); ++i)
        if (rooms_[i].at.type == "temple") return static_cast<int>(i);
    return -1;
}

int World::temple_monks() const {
    return static_cast<int>(std::count_if(peeps_.begin(), peeps_.end(), hired_monk));
}

int World::temple_visitors() const {
    return static_cast<int>(std::count_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        return p.job == Peep::Job::kUse && p.act == Peep::kVisits && p.target >= 0 &&
               rooms_[static_cast<size_t>(p.target)].at.type == "temple";
    }));
}

bool World::stones_ready() const {
    return temple_.stones == kAllStones && std::count_if(peeps_.begin(), peeps_.end(), [](const Peep& p) {
                                               return p.race == kPenitent;
                                           }) >= kTempleStones;
}

// Twelve by twelve free cells for the temple, the nearest to the middle of the player's bio deck (the exe, 0x41F080);
// nothing if there are none. assumption: the original flattens whatever is there, here it takes the next free spot.
std::optional<std::array<int, 2>> World::temple_site() const {
    const Span& bio = span(Deck::kBio);
    if (!bio.count || locked(Deck::kBio)) return std::nullopt;
    const Footprint size = room_footprint({"temple", 0, 0, Deck::kBio});
    const int x0 = bio.first_cell() + bio.count / 2 * kSegmentCellsAlong + kSegmentCellsAlong / 2 - size.along / 2;
    const int y0 = kSegmentCellsAcross / 2 - size.across / 2;
    std::optional<std::array<int, 2>> best;
    int nearest = 0;
    for (int y = 1; y + size.across < kSegmentCellsAcross; ++y)
        for (int x = bio.first_cell() + 1; x + size.along < bio.end_cell(); ++x) {
            const int far = (x - x0) * (x - x0) + (y - y0) * (y - y0);
            if (best && far >= nearest) continue;
            bool free = true;
            for (int j = 0; free && j < size.across; ++j)
                for (int i = 0; free && i < size.along; ++i) free = free_cell(Deck::kBio, x + i, y + j);
            if (free) best = std::array<int, 2>{x, y}, nearest = far;
        }
    return best;
}

void World::enter_temple(Peep& p) {
    Room& temple = rooms_[static_cast<size_t>(p.target)];
    p.job = Peep::Job::kUse;
    p.busy = 0, p.stride = 0, p.place = 0, p.charge = 0;
    p.spot = {p.x * kUnit + kUnit / 2, p.y * kUnit + kUnit / 2, p.x * kUnit + kUnit / 2, p.y * kUnit + kUnit / 2};
    p.act = temple_works(p) ? Peep::kWanders : p.race == kPenitent ? Peep::kKneels : Peep::kVisits;
    if (p.act == Peep::kKneels) {
        // The first stone that stands and has nobody before it (the exe, 0x47C340). Who finds none waits: only the
        // twelve on the stones ascend (0x47BFF0).
        int slot = 0;
        while (slot < kTempleStones && std::any_of(
                                           peeps_.begin(), peeps_.end(),
                                           [&](const Peep& o) {
                                               return o.number != p.number && o.act == Peep::kKneels &&
                                                      o.job == Peep::Job::kUse && o.place == slot;
                                           }))
            ++slot;
        if (slot == kTempleStones) return void(p.job = Peep::Job::kIdle);
        p.place = slot;
        step_to(p, temple_spot(temple, temple_stone_angle(slot), kKneelRadius));
    }
    if (p.act == Peep::kVisits) ++temple.uses;
}

// Back to the cell it came in by.
void World::leave_temple(Peep& p) {
    p.act = Peep::kLeaves;
    p.thieving = false;
    step_to(p, {p.x * kUnit + kUnit / 2, p.y * kUnit + kUnit / 2});
}

// A hired monk without a temple builds one (the exe, 0x41E690 and 0x41F080), else works in it; false: it has nothing
// to do there.
bool World::seek_temple(Peep& p) {
    if (locked(Deck::kBio)) return false;
    const int temple = temple_room();
    if (temple >= 0) {
        const int there = static_cast<int>(std::count_if(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
            return temple_works(o) && o.target == temple && (o.job == Peep::Job::kGo || o.job == Peep::Job::kUse);
        }));
        if (there >= kMonksOnDuty) return false;
        p.job = Peep::Job::kGo, p.target = temple, p.place = -1, p.since = -1;
        return true;
    }
    // The search for a place costs; once a second is often enough.
    if ((round_ + p.number) % kRoundsPerSecond != 0 ||
        std::any_of(peeps_.begin(), peeps_.end(), [](const Peep& o) { return o.job == Peep::Job::kBuildTemple; }))
        return false;
    const std::optional<std::array<int, 2>> site = temple_site();
    if (!site) return false;
    const Footprint size = room_footprint({"temple", 0, 0, Deck::kBio});
    p.job = Peep::Job::kBuildTemple;
    p.target = grid_cell(site->at(0) + size.along / 2, site->at(1) + size.across / 2);
    p.busy = 0;
    return true;
}

void World::raise_temple(Peep& p) {
    if (temple_room() >= 0 || !p.resident) {
        p.job = Peep::Job::kIdle;
        return;
    }
    if (p.deck != Deck::kBio) {
        if (locked(Deck::kBio) || ride(p, Deck::kBio) < 0) p.job = Peep::Job::kIdle;
        return;
    }
    if (!p.busy) {
        const int there = approach(p, {p.target});
        if (there < 0) p.job = Peep::Job::kIdle;
        if (there > 0) p.busy = 1;
        return;
    }
    // The wrath of Zedem: a cloud of fire high over the monk for a quarter of ZEDEM_WRATH_LIFETIME. The temple comes
    // down out of it in its last kTempleDescent rounds.
    if (p.busy == 1) {
        temple_.wrath = 1;
        temple_.wrath_height = tuned("ZEDEM_WRATH_HEIGHT", 1268);
        temple_.wrath_at = {grid_x(p.target) + 0.5f, grid_y(p.target) + 0.5f};
    }
    if (++p.busy <= tuned("ZEDEM_WRATH_LIFETIME", 600) / 4 - kTempleDescent) return;
    const Footprint size = room_footprint({"temple", 0, 0, Deck::kBio});
    RoomPlacement at{"temple", grid_x(p.target) - size.along / 2, grid_y(p.target) - size.across / 2, Deck::kBio};
    bool free = true;
    for (int y = at.y; free && y < at.y + size.across; ++y)
        for (int x = at.x; free && x < at.x + size.along; ++x) free = free_cell(Deck::kBio, x, y);
    p.job = Peep::Job::kIdle;
    if (!free) return;  // something has come to stand there
    plants_.erase(std::remove_if(plants_.begin(), plants_.end(),
                                 [&](const Plant& plant) {
                                     const int in = way_along(at.x, plant.x);
                                     return in >= 0 && in < size.along && plant.y >= at.y &&
                                            plant.y < at.y + size.across;
                                 }),
                  plants_.end());
    land_.level(grid_x(p.target), grid_y(p.target), 10, kLandWaterLevel);
    add_room(at, size);
    const Temple wrath = temple_;
    temple_ = {};
    temple_.wrath = wrath.wrath, temple_.wrath_height = wrath.wrath_height, temple_.wrath_at = wrath.wrath_at;
    temple_.descent = wrath.wrath_height;
    p.target = static_cast<int>(rooms_.size()) - 1;
    enter_temple(p);
}

bool World::stones_moving() const {
    for (int n = 0; n < kTempleStones; ++n)
        if (temple_.stones >> n & 1 && temple_.height[static_cast<size_t>(n)] > 0) return true;
    return false;
}

// Visitors pray, penitents kneel and monks work: a round of somebody in the temple.
void World::worship(Peep& p) {
    const bool walking = temple_walks(p);
    if (walking) ++p.stride;
    if (p.act == Peep::kLeaves) {
        if (!temple_walks(p)) p.job = Peep::Job::kIdle, p.place = -1, p.act = Peep::kVisits, p.stride = 0;
        return;
    }
    if (p.act == Peep::kKneels) {
        // They stay while they are twelve and the stones are (0x47B940).
        if (!stones_ready() && temple_.state < 2) return leave_temple(p);
        if (!walking) turn_to(p, temple_spot(rooms_[static_cast<size_t>(p.target)], 0, 0));
        return;
    }
    if (p.act == Peep::kVisits) return pray(p, walking);
    // A monk. He looks after himself first.
    if (!temple_works(p)) return leave_temple(p);
    if (p.act == Peep::kWanders && called_away(p)) return leave_temple(p);
    if (walking) return;
    serve_temple(p);
}

// A spot somewhere around the middle of the temple, least to least + wide from it.
std::array<int, 2> World::temple_somewhere(const Room& temple, int least, int wide) {
    const int angle = dice_.next() % 1024, radius = least + dice_.next() % wide;
    return temple_spot(temple, static_cast<float>(angle), radius);
}

// A visitor walks about, looks at the middle and waits for a monk to bless it.
void World::pray(Peep& p, bool walking) {
    const Room& temple = rooms_[static_cast<size_t>(p.target)];
    if (p.place == kBlessed) {
        if (--p.busy > 0) return;
        // Who gave it: no monk, no blessing.
        if (const Peep* monk = peep(p.charge)) bless(p, *monk);
        return leave_temple(p);
    }
    if (p.place == kAwaits) {
        if (std::none_of(peeps_.begin(), peeps_.end(),
                         [&](const Peep& o) { return temple_works(o) && o.charge == p.number; }))
            p.place = 2;  // the monk did not come
        return;
    }
    if (walking) return;
    switch (p.place % 3) {
        case 0:
            step_to(p, temple_somewhere(temple, 300, 600));
            ++p.place;
            break;
        case 1:
            turn_to(p, temple_spot(temple, 0, 0));
            ++p.place;
            break;
        default:
            if (dice_.next() % 256 == 0 && ++p.place >= 12) leave_temple(p);
    }
}

// A round of a monk that stands in the temple.
void World::serve_temple(Peep& p) {
    const Room& temple = rooms_[static_cast<size_t>(p.target)];
    const auto peep_of = [&](int number) {
        for (Peep& o : peeps_)
            if (o.number == number && o.job == Peep::Job::kUse && o.act == Peep::kVisits && o.target == p.target)
                return &o;
        return static_cast<Peep*>(nullptr);
    };
    switch (p.act) {
        case Peep::kWanders:
            return find_temple_work(p);
        case Peep::kComes:
            if (const Peep* o = peep_of(p.charge)) turn_to(p, {o->spot[2], o->spot[3]});
            p.act = Peep::kBlesses, p.busy = 0;
            return;
        case Peep::kBlesses:
            if (++p.busy < kGestureRounds) return;
            if (Peep* o = peep_of(p.charge); o && o->place == kAwaits) {
                // The sooner the better the monk is (MONK_BLESS_TIME_*), in steps of two rounds.
                const float slow = static_cast<float>(tuned("MONK_BLESS_TIME_UNSKILLED", 15));
                const float quick = static_cast<float>(tuned("MONK_BLESS_TIME_SKILLED", 2));
                const float skill = static_cast<float>(p.talent[0]) / 5;
                o->place = kBlessed;
                o->charge = p.number;
                o->busy = 2 * std::max(1, static_cast<int>((slow + (quick - slow) * skill) * 0.75f));
            }
            break;
        case Peep::kFetches:
            turn_to(p, temple_spot(temple, temple_stone_angle(p.place), kStoneRadius));
            p.act = Peep::kPuts, p.busy = 0;
            return;
        case Peep::kPuts:
            if (++p.busy < kGestureRounds) return;
            temple_.stones |= 1 << p.place;
            temple_.removing &= ~(1 << p.place);
            temple_.height[static_cast<size_t>(p.place)] = tuned("STONE_RISE", 650);
            break;
        default:  // the ritual
            if (temple_.state == 1) return;
    }
    p.act = Peep::kWanders, p.busy = 0, p.charge = 0, p.place = 0;
}

// A monk with nothing in hand: a visitor to bless, a stone to set, the ritual, or a walk.
void World::find_temple_work(Peep& p) {
    const Room& temple = rooms_[static_cast<size_t>(p.target)];
    for (Peep& o : peeps_) {
        if (o.job != Peep::Job::kUse || o.act != Peep::kVisits || o.target != p.target || temple_walks(o) ||
            o.place >= kAwaits || o.place % 3 != 2)
            continue;
        o.place = kAwaits;
        p.charge = o.number;
        p.act = Peep::kComes;
        step_to(p, {o.spot[2] + 200, o.spot[3]});
        return;
    }
    const int monks = std::min(temple_monks(), kMonksOnDuty);
    int there = 0, taken = temple_.stones;
    for (int i = 0; i < kTempleStones; ++i) there += (temple_.stones & ~temple_.removing) >> i & 1;
    for (const Peep& o : peeps_)
        if ((o.act == Peep::kFetches || o.act == Peep::kPuts) && o.job == Peep::Job::kUse)
            taken |= 1 << o.place, ++there;
    if (there < monks && taken != kAllStones) {
        int stone = dice_.next() % kTempleStones;
        while (taken >> stone & 1) stone = (stone + 1) % kTempleStones;
        p.place = stone;
        p.act = Peep::kFetches;
        step_to(p, temple_spot(temple, temple_stone_angle(stone), kStoneRadius - 200));
        return;
    }
    if (temple_.state == 1) {
        p.act = Peep::kPraises;
        turn_to(p, temple_spot(temple, 0, 0));
        return;
    }
    if (--p.busy > 0) return;
    step_to(p, temple_somewhere(temple, 900, 300));
    p.busy = 2 * kRoundsPerSecond;
}

// What a blessing does, and whom it wins for Zedem (the exe, 0x47CB20 and 0x41F320). A criminal monk wins nobody;
// one who is not hired curses instead, and the police hear of it.
void World::bless(Peep& p, const Peep& monk) {
    if (monk.crime && !monk.resident) {
        change(p, data_.mood("MOOD_BLESSING_CRIMINAL", p.race));
        return alarm_police(monk);
    }
    change(p, data_.mood("MOOD_BLESSING", p.race));
    const auto monks =
        std::count_if(peeps_.begin(), peeps_.end(), [](const Peep& o) { return o.race == "zedem_monk" && !o.side; });
    if (monk.crime || p.spy || p.side || p.race == kPenitent || monks >= kMonksMost) return;
    const int none = tuned("PENITENT_CHANCE_NO_MIND", 50), full = tuned("PENITENT_CHANCE_MAX_MIND", -50);
    if (dice_.next() % 100 >= none + p.needs[kMind] * (full - none) / kNeedMost) return;
    ++converted_;
    p.race = kPenitent;
    p.resident = false;
    p.money = p.rank = p.disease = p.skin = p.strength = p.crime = 0;
    p.patient = p.thieving = p.wrapper = false;
    p.detour = -1, p.partner = 0;
    const std::vector<int>& born = data_.mood("MOOD_AT_BIRTH", p.race);
    for (size_t i = 0; i < born.size() && i < p.needs.size(); ++i) p.needs[i] = std::min(kNeedMost, born[i]);
}

// A round of the temple itself (the exe, 0x47B940).
void World::tend_temple() {
    if (temple_.wrath) ++temple_.wrath;
    if (temple_.wrath >= tuned("ZEDEM_WRATH_LIFETIME", 600) / 4) temple_.wrath = 0;
    const int room = temple_room();
    if (room < 0) {
        if (!temple_.wrath) temple_ = {};
        return;
    }
    const int fall = (tuned("ZEDEM_WRATH_HEIGHT", 1268) + kTempleDescent - 1) / kTempleDescent;
    temple_.descent = std::max(0, temple_.descent - fall);
    const int rise = tuned("STONE_RISE", 650), rate = tuned("STONE_RATE", 2);
    bool moving = false;
    for (int i = 0; i < kTempleStones; ++i) {
        int& height = temple_.height[static_cast<size_t>(i)];
        if (!(temple_.stones >> i & 1)) continue;
        if (temple_.removing >> i & 1) {
            height += rate, moving = true;
            if (height >= rise) temple_.stones &= ~(1 << i), temple_.removing &= ~(1 << i), height = 0;
        } else if (height > 0) {
            height = std::max(0, height - rate), moving = true;
        }
    }
    int claimed = 0, kneeling = 0;
    for (const Peep& p : peeps_)
        if (p.job == Peep::Job::kUse && p.act == Peep::kKneels) {
            claimed |= 1 << p.place;
            if (!temple_walks(p)) kneeling |= 1 << p.place;
        }
    // More stones than monks: one of those nobody kneels before goes again.
    if (temple_.state < 2 && !moving && round_ % 16 == 0) {
        int there = 0;
        std::vector<int> spare;
        for (int i = 0; i < kTempleStones; ++i) {
            there += temple_.stones >> i & 1;
            if (temple_.stones >> i & ~claimed >> i & 1) spare.push_back(i);
        }
        if (there > std::min(temple_monks(), kMonksOnDuty) && !spare.empty())
            temple_.removing |= 1 << spare[static_cast<size_t>(dice_.next()) % spare.size()];
    }
    const bool full = temple_.stones == kAllStones && kneeling == kAllStones;
    if (temple_.state == 0) {
        if (full) temple_.state = 1, temple_.progress = 0;
    } else if (temple_.state == 1) {
        if (!full)
            temple_.state = 0;
        else if (++temple_.progress >= kRitualRounds)
            temple_.state = 2, temple_.progress = 0;
    } else {
        // The penitents rise, then they and the stones fade.
        const int fade = tuned("STONE_FADE_AFTER", 360);
        temple_.progress += 4;
        temple_.state = temple_.progress > fade ? 3 : 2;
        if (temple_.progress <= fade + 255) return;
        peeps_.erase(std::remove_if(peeps_.begin(), peeps_.end(),
                                    [](const Peep& p) { return p.job == Peep::Job::kUse && p.act == Peep::kKneels; }),
                     peeps_.end());
        temple_ = {};
        ++ascensions_;
    }
}

}  // namespace startopia
