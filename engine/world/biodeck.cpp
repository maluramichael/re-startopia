// Visitors on the bio deck: which segment draws them, where they stay there and what that does to their mood
// (docs/engine/biodeck.md, "Visits to the bio deck").
#include <algorithm>
#include <array>

#include "world/world.h"

namespace startopia {
namespace {

// In the order of climate_scores; the last one is for a spot under water.
constexpr const char* kRompMoods[] = {"MOOD_BIOROMP_COLD_DRY", "MOOD_BIOROMP_MOD_DRY", "MOOD_BIOROMP_HOT_DRY",
                                      "MOOD_BIOROMP_COLD_MED", "MOOD_BIOROMP_MOD_MED", "MOOD_BIOROMP_HOT_MED",
                                      "MOOD_BIOROMP_COLD_WET", "MOOD_BIOROMP_MOD_WET", "MOOD_BIOROMP_HOT_WET",
                                      "MOOD_BIOROMP_WATER"};
constexpr int kWater = 9;
// The exe divides the sums of a segment by 17 x 32 spots of 255 (the float at 0x73E5D8).
constexpr float kSegmentFull = 17 * 32 * 255;
constexpr int kBadNeedScore = 3000;  // what getting a need out of the bad is worth

}  // namespace

// The exe, 0x433300, its end: every own segment scores the fun its climates would give that race, and more if that
// gets it out of its bad mood about fun; only the best one above the threshold counts.
// ponytail: the original draws by lot between this score times BIODECK_SCORE_SCALEUP and those of the rooms; here
// the rooms are only scored by their need, so the bio deck gets who wants none of them. Its scaling by an entry
// price is left out, the engine has no price for the bio deck.
int World::romp_segment(const Peep& p) const {
    if (locked(Deck::kBio) || !data_.moods.count(kRompMoods[kWater])) return -1;
    const int needed = tuned("PEEP_USE_BIODECK_SCORE_NEEDED", 300);
    const int fun = p.needs[kFun], cutoff = data_.mood("CUTOFF_BAD_FUN", p.race)[0];
    const int lacking = kNeedMost - fun;
    if (lacking + (fun < cutoff ? kBadNeedScore : 0) <= needed) return -1;  // no segment can be worth it
    std::array<int, 10> liked{};
    for (size_t i = 0; i < liked.size(); ++i) liked[i] = data_.mood(kRompMoods[i], p.race).at(kFun);
    const float uses = static_cast<float>(tuned("ROOM_AVERAGE_USE_COUNT_BIODECK", 1));
    int best = -1, most = needed;
    for (int s = span(Deck::kBio).first; s < span(Deck::kBio).end(); ++s) {
        const SegmentLand land = land_.segment(s);
        float sum = static_cast<float>(land.wet) * static_cast<float>(liked[kWater]);
        for (size_t i = 0; i < land.climate.size(); ++i)
            sum += static_cast<float>(land.climate[i]) * static_cast<float>(liked[i]);
        const int gain = std::clamp(static_cast<int>(sum / kSegmentFull * uses), 0, lacking);
        const int score = gain + (fun < cutoff && fun + gain >= cutoff ? kBadNeedScore : 0);
        if (score > most) best = s & (kRingSegments - 1), most = score;
    }
    return best;
}

bool World::seek_romp(Peep& p) {
    // Looked at every five seconds: the land of every segment is counted for it.
    if ((round_ + p.number) % (5 * kRoundsPerSecond)) return false;
    const int segment = romp_segment(p);
    if (segment < 0) return false;
    p.job = Peep::Job::kRomp, p.place = segment, p.target = -1, p.busy = 0;
    return true;
}

// The exe, 0x4B55D0: one in four goes to the highest spot of the segment, the others to the best of four spots around
// its middle, by the climate the race likes most (0x4330D0); one that likes water takes a wet one.
std::array<int, 2> World::romp_spot(const Peep& p, int segment) {
    if (sow_.next() % 4 == 0) {
        const SegmentLand land = land_.segment(segment);
        return {land.top_x, land.top_y};
    }
    size_t favourite = 0;
    for (size_t i = 1; i <= kWater; ++i)
        if (data_.mood(kRompMoods[i], p.race).at(kFun) > data_.mood(kRompMoods[favourite], p.race).at(kFun))
            favourite = i;
    // In 256ths of a cell: the middle of the segment, and up to four cells from it.
    const int middle_x = segment * kSegmentCellsAlong * 256 + 0x400 + sow_.next() % 0x7FF;
    const int middle_y = 0xC00 + sow_.next() % 0x7FF;
    std::array<int, 2> best{};
    int most = -1;
    for (int tries = 0; tries < 4; ++tries) {
        const int x = (middle_x + sow_.next() % 0x3FF - sow_.next() % 0x3FF) / 256;
        const int y = (middle_y + sow_.next() % 0x3FF - sow_.next() % 0x3FF) / 256;
        const LandCell& c = land_.at(x, y);
        const bool wet = c.water > kLandWetDepth;
        const int score = favourite == kWater ? (wet ? 255 : 0)
                          : wet               ? 0
                                              : climate_scores(c.temperature, c.humidity)[favourite];
        if (score > most) best = {x, y}, most = score;
    }
    return best;
}

// The exe, 0x4B55D0: after PEEP_BIODECKING_HANG_TIME rounds the mood of the spot it is on, each climate by its share
// there; in water that of the water. A chat on the way holds the time up.
void World::romp(Peep& p) {
    const auto stop = [&p] { p.job = Peep::Job::kIdle, p.place = -1, p.busy = 0; };
    if (locked(Deck::kBio) || !span(Deck::kBio).has(p.place)) return stop();
    if (p.deck != Deck::kBio) {
        if (ride(p, Deck::kBio) < 0) stop();
        return;
    }
    if (p.target < 0) {
        const std::array<int, 2> spot = romp_spot(p, p.place);
        if (!blocked(Deck::kBio, spot[0], spot[1])) p.target = grid_cell(spot[0], spot[1]);
        return;  // else another one in the next round
    }
    if (p.busy == 0) {
        const int there = approach(p, {p.target});
        if (there < 0) stop();
        if (there <= 0) return;
    }
    if (++p.busy < tuned("PEEP_BIODECKING_HANG_TIME", 100)) return;
    const LandCell& c = land_.at(p.x, p.y);
    if (c.water > kLandWetDepth) {
        change(p, data_.mood(kRompMoods[kWater], p.race));
    } else {
        const std::array<uint8_t, 9> scores = climate_scores(c.temperature, c.humidity);
        std::array<float, kNeeds> sum{};
        for (size_t i = 0; i < scores.size(); ++i) {
            const std::vector<int>& by = data_.mood(kRompMoods[i], p.race);
            for (size_t need = 0; need < std::min(sum.size(), by.size()); ++need)
                sum[need] += static_cast<float>(by[need] * scores[i]) / 255;
        }
        std::vector<int> by(sum.size());
        std::transform(sum.begin(), sum.end(), by.begin(), [](float v) { return static_cast<int>(v); });
        change(p, by);
    }
    stop();
}

}  // namespace startopia
