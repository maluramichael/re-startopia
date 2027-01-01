// What draws a peep with nothing to do: the rooms and the bio deck are scored alike, then one is drawn
// (docs/engine/simulation.md, "What a peep does next").
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#include "world/service.h"
#include "world/world.h"

namespace startopia {
namespace {

constexpr Service kServices[] = {
    {"lavotron", kToilet, "MOOD_INC_LAVOTRONING"},
    {"vendor", kNourishment, "MOOD_INC_USE_VENDING_MACHINE"},
    {"berth", kSleep, "MOOD_INC_RESTING"},
    {"hotel_one", kSleep, "MOOD_INC_HOTEL_ONE"},
    {"hotel_two", kSleep, "MOOD_INC_HOTEL_TWO"},
    {"hotel_three", kSleep, "MOOD_INC_HOTEL_THREE"},
    {"shop_general", kFun, "MOOD_INC_SHOPPING_GENERAL"},
    {"shop_music", kFun, "MOOD_INC_SHOPPING_MUSIC"},
    {"love_nest", kLove, "MOOD_INC_LOVING"},
    {"disco", kFun, "MOOD_INC_DANCING"},
    {"holosuite", kFun, "MOOD_INC_HOLOSUITE"},
    {"orophux", kFun, "MOOD_INC_OROPHUXING"},
    {"casino", kFun, "MOOD_INC_GAMBLE_WIN"},
    {"fountain", kFun, "MOOD_INC_FOUNTAIN"},
    {"rough_bar", kFun, "MOOD_INC_ROUGH_BAR"},
    {"cocktail_bar", kFun, "MOOD_INC_COCKTAIL_BAR"},
    {"beer_bar", kFun, "MOOD_INC_BEER_BAR"},
    {"slugpartment", kFun, "MOOD_INC_SLUG_BAR"},
    {"viewing_gallery", kFun, "MOOD_INC_GALLERY"},
    {"temple", kSoul, "MOOD_INC_TEMPLE"},
};

struct Limit {
    Need need;
    const char* cutoff;
};
// A need below one of these is a bad one (the exe, 0x4BE000); the moods files name the need of each ("TESTS:").
constexpr Limit kLimits[] = {
    {kLove, "CUTOFF_HORNY"},      {kNourishment, "CUTOFF_UNDERNOURISHED"},
    {kSleep, "CUTOFF_TIRED"},     {kFun, "CUTOFF_DEPRESSION"},
    {kFun, "CUTOFF_BORED"},       {kMind, "CUTOFF_LEAVE"},
    {kBody, "CUTOFF_ILLNESS"},    {kBody, "CUTOFF_DIE"},
    {kSoul, "CUTOFF_CORRUPTION"}, {kSoul, "CUTOFF_PSYCHOTIC"},
    {kToilet, "CUTOFF_BURSTING"}, {kToilet, "CUTOFF_MUSTGO"},
};
constexpr int kScoredNeeds = kToilet + 1;  // all but the drunkness
constexpr double kBadNeedScore = 3000;     // what getting one need out of the bad is worth
constexpr double kDrawn = 32768;           // the exe draws fifteen bits

}  // namespace

const Service* service(const std::string& room) {
    for (const Service& s : kServices)
        if (room == s.room) return &s;
    return nullptr;
}

// The exe, 0x433A00: what so many increments of a mood would add to the needs, and more for every limit it gets one
// over. costs: what the price does on top, off times; nullptr: nothing.
double World::expected_gain(const Peep& p, const std::vector<int>& mood, double uses, const std::vector<int>* costs,
                            double off) const {
    std::array<double, kScoredNeeds> needs{};
    double gain = 0;
    for (size_t i = 0; i < needs.size(); ++i) {
        needs[i] = p.needs[i];
        const double by = (i < mood.size() ? uses * mood[i] : 0) + (costs && i < costs->size() ? off * (*costs)[i] : 0);
        if (by <= 0) continue;
        needs[i] = std::min<double>(kNeedMost, needs[i] + by);
        gain += needs[i] - p.needs[i];
    }
    if (gain <= 0) return 0;
    for (const Limit& limit : kLimits) {
        if (!data_.moods.count(limit.cutoff)) continue;
        const int least = data_.mood(limit.cutoff, p.race)[0];
        if (p.needs[limit.need] < least && needs[limit.need] >= least) gain += kBadNeedScore;
    }
    return gain;
}

// How often a guest gets the increment of its room: until it has slept, otherwise a number of the type's.
double World::expected_uses(const Peep& p, const Room& room, const std::vector<int>& mood) const {
    const bool bed = room.at.type == "berth" || hotel_stars(room.at.type);
    if (bed && mood[kSleep] > 0) return static_cast<double>(kNeedMost - p.needs[kSleep]) / mood[kSleep];
    char name[32];
    std::snprintf(name, sizeof(name), "ROOM_AVERAGE_USE_COUNT_%04d", room_number(room.at.type));
    return tuned(name, 1);
}

// Who is no guest of the room whatever it does for the needs.
bool World::shuns(const Peep& p, const Room& room) const {
    const std::string& type = room.at.type;
    // A Siren does not seek love where she would be the one to give it, and a hired monk works in the temple.
    if (type == "love_nest") return p.resident && (p.race == "siren" || p.race == "male_siren");
    if (type == "temple") return p.resident && p.race == "zedem_monk";
    // Who has something urgent to do would leave a bar or a disco again at once.
    return (bar_room(type) || type == "disco") && in_a_hurry(p);
}

// The exe, 0x433300: squares as the crow flies, the longer side and half the shorter one. A walk through the lift adds
// nothing but what the tuning says (0 in the exe).
int World::squares_to(const Peep& p, const Room& room) const {
    const int along = std::abs(way_along(p.x, room.at.x + room.size.along / 2));
    const int across = std::abs(room.at.y + room.size.across / 2 - p.y);
    return std::max(along, across) + std::min(along, across) / 2 +
           (room.at.deck == p.deck ? 0 : tuned("ROOM_SCORE_DISTANCE_FOR_CHANGE_DECK", 0));
}

// Near enough to see whether a place is free (the exe, 0x426FE0).
bool World::sees_places(const Peep& p, const Room& room) const {
    const int reach = tuned("PEEP_BAGSY_DIST", 1000) / 256 + tuned("PEEP_BAGSY_ERROR", 3);
    const int along = way_along(room.at.x, p.x), across = p.y - room.at.y;
    return room.at.deck == p.deck && along >= -reach && along <= room.size.along + reach && across >= -reach &&
           across <= room.size.across + reach;
}

// The exe, 0x433300. Only rooms that work are looked at: to one without power the original walks for nothing. Nor is
// there a factor for the rooms of an enemy.
std::vector<World::Option> World::rooms_for(const Peep& p) const {
    const double needed = tuned("PEEP_USE_ROOM_SCORE_NEEDED", 1000);
    const double needed_gain = tuned("PEEP_USE_ROOM_SCORE_NEEDED_PURE", 0);
    const double ready = tuned_real("ROOM_SCORE_BUILT", 3) * tuned_real("ROOM_SCORE_POWERED", 2);
    const double per_square = tuned_real("ROOM_SCORE_SCALE_PER_SQUARE", 0.99f);
    std::vector<Option> found;
    std::optional<Ways> from;
    for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
        const Room& r = rooms_[static_cast<size_t>(i)];
        const Service* const s = service(r.at.type);
        if (!s || shuns(p, r)) continue;
        const int food = r.at.type == "vendor" ? favourite_food(r, p.race) : -1;
        // The temple draws by the blessing, not by what praying does (the exe, 0x432AC0).
        const std::vector<int>& mood = food >= 0               ? food_mood(food, p.race)
                                       : r.at.type == "temple" ? data_.mood("MOOD_BLESSING", p.race)
                                                               : data_.mood(s->mood, p.race);
        const double off = p.resident ? 0 : price_factor(r) - 1.0;
        const char* const felt = off > 0 ? "MOOD_COSTS_DOUBLE" : "MOOD_COSTS_ZERO";
        const bool counts = off != 0 && data_.moods.count(felt) && tuned("ROOM_MOOD_COSTS_USE", 1);
        const double gain = expected_gain(p, mood, expected_uses(p, r, mood),
                                          counts ? &data_.mood(felt, p.race) : nullptr, std::abs(off));
        if (gain <= 0 || gain < needed_gain || !offers(i)) continue;
        if (!from) from = ways(p.deck, p.x, p.y);
        if (way_to(*from, p.deck, r) < 0) continue;
        const auto claimed = std::count_if(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
            return o.number != p.number && o.target == i && (o.job == Peep::Job::kGo || o.job == Peep::Job::kUse);
        });
        const int full = static_cast<int>(claimed) / std::max(1, places_of(r));
        double score = gain * std::pow(per_square, squares_to(p, r)) * ready * (p.resident ? 1.0 : price_weight(r));
        if (!full && sees_places(p, r)) score *= tuned_real("ROOM_SCORE_HAS_SPACE", 2);
        // ponytail: in the original who finds a room full is sent away and the room scores that much less for
        // ROOM_PRESSURE_PERSISTENCE seconds. Here guests queue: a full room scores as little, so that only those with a
        // pressing need line up, and among full ones the shorter queue counts more.
        const double pressure = tuned_real("ROOM_PRESSURE_PENALTY", 0.3f);
        if (score * (full ? pressure : 1) <= needed) continue;
        found.push_back({score * std::pow(pressure, full), i, 0});
    }
    return found;
}

bool World::wants(const Peep& p) const {
    return !rooms_for(p).empty() || romp_for(p).has_value();
}

// The exe, 0x4272A0: a draw by weight, the best first. It draws fifteen bits and the scores mostly lie above them, so
// that the best one nearly always wins: a second one only has a chance where the best is below 32768.
std::optional<World::Option> World::draw(const Peep& p) {
    std::vector<Option> found = rooms_for(p);
    // Who wants no room looks at the bio deck every five seconds: the land of every segment is counted for it.
    if (!found.empty() || (round_ + p.number) % (5 * kRoundsPerSecond) == 0)
        if (const std::optional<Option> romp = romp_for(p)) found.push_back(*romp);
    if (found.empty()) return {};
    std::stable_sort(found.begin(), found.end(), [](const Option& a, const Option& b) { return a.score > b.score; });
    double sum = 0;
    for (const Option& o : found) sum += o.score;
    double left = std::fmod(chance_.next() % static_cast<int>(kDrawn), std::floor(sum));
    for (const Option& o : found) {
        left -= o.score;
        if (left < 0) return o;
    }
    return found.back();
}

}  // namespace startopia
