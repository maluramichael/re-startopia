// The land of the bio deck: one height, temperature, humidity and water depth for every spot of the deck. The original
// builds it when a level starts (Map::GenerateTerrain, 0x4B3890), lets the player's brushes shape it (0x4B5180,
// 0x4B3150, 0x4B3300) and moves its water every round (0x4B4810, 0x4B4380). docs/engine/biodeck.md, "Bio deck land".
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

#include "world/floor.h"

namespace startopia {

class Archive;
struct ClassData;

constexpr int kLandColumns = 256;  // along the ring, sixteen to a segment
constexpr int kLandRows = 33;      // across the tube; the last row is the first again (the hull wall at both sides)

// One spot. The original keeps 8 bytes of it: height, temperature, humidity, water and a byte for how deep it looks.
struct LandCell {
    int16_t height = 0;
    uint8_t temperature = 128;
    uint8_t humidity = 128;
    int16_t water = 0;  // depth of the water on it, above the land
    uint8_t murk = 0;   // water * 4, at most 255: how dark the water over it is drawn
};

// What the "build changers" files set (the LAND_* and ALT_SCALER tunings). The defaults are the exe's.
struct LandTuning {
    int max_height_center = 2050, max_height_edges = 780;
    int max_water_center = 4000, max_water_edges = 900;
    int min_height = -600;
    int alt_scaler = 80;
    int temperature_offset = 128, humidity_offset = 128;
    int temperature_scaler = -10, humidity_scaler = 40;
    int swell_time = 34, undelay = 3;
    int water_processing = 250;
    float violence_height = 7, violence_water = 52, violence_humidity = 12, violence_temperature = 12;
    float raise_radius = 1.12f, raise_radius_min = 1;

    // The values the class data names, the others stay.
    static LandTuning from(const ClassData& data);
};

// The sea level the original starts its water at (the float at 0x00C986F8, -400 in the running game).
constexpr int kLandWaterLevel = -400;

// Water deeper than this counts as wet: no climate, no dry spot (0x4B3F70, 0x4B55D0).
constexpr int kLandWetDepth = 50;

// What the original adds up for one segment (0x4B3F70), for the peeps who visit the bio deck.
struct SegmentLand {
    std::array<int, 9> climate{};  // climate_scores summed over the dry spots
    int wet = 0;                   // 255 for every spot deeper than kLandWetDepth: its tenth sum
    int top_x = 0, top_y = 0;      // the highest spot, the first of them row by row
};

class Land {
public:
    // What a brush changes. The numbers are the original's (0x4B3150).
    enum class Quantity { kHeight = 0, kTemperature = 1, kHumidity = 2 };

    // The land the original makes of a level seed: one number goes to the mission loader, the next 3 x 31 x 256 to the
    // land (the same count lay_floor skips), then the water settles in the dips.
    static Land generate(uint32_t seed, const LandTuning& tuning = {});
    // Flat land with no water, for tests.
    explicit Land(const LandTuning& tuning = {});

    const LandTuning& tuning() const { return tuning_; }
    // x wraps around the ring, y goes from 0 to 32.
    const LandCell& at(int x, int y) const { return cells_[index(x, y)]; }
    // The highest height and the lowest water a spot may have in its row: the land rises towards the middle of the
    // tube.
    int edge_height(int row) const { return edge_height_[static_cast<size_t>(row)]; }
    int edge_water(int row) const { return edge_water_[static_cast<size_t>(row)]; }

    // The player's brush, as 0x4B3150 does it with the size 1 to 8 of the command (0x4B5180): radius is
    // raise_radius x size + raise_radius_min, the amount the size with a sign. The land only gets a new target, it
    // swells there over the next rounds. A spot of the brush takes the share of the amount that its distance leaves.
    // With a clearly nonzero amount the target moves by that share times the tuning's violence; with amount 0 the
    // spots slide towards what the middle of the brush has ("smooth").
    void brush(Quantity what, int x, int y, float radius, float amount);
    // One command of the original's stream (0x4B5180): bits 0-1 what (0 land, 1 water, 2 humidity, 3 temperature),
    // bits 2-4 the size less one, bit 6 smoothing, bit 7 raising.
    void command(int x, int y, uint8_t bits);
    // Sets the spot to that height and lets the circle around it slide towards it over the next rounds.
    void level(int x, int y, int radius, int height);
    // Water to a spot (positive) or away from it (negative, as far as it has any). It runs off over the next rounds.
    void add_water(int x, int y, int amount);
    // A meteor's crater (Terrain::Crater, 0x4B36F0): a bowl around the spot, deepest in the middle and nowhere higher
    // than the land was. It sinks in over the next rounds, from the middle outwards.
    void crater(int x, int y, int radius);

    // One round: the land swells towards its targets, the water flows, up to water_processing x 4 spots.
    void step();
    // Nothing swells and no water is on its way.
    bool settled() const { return targets_.empty() && queue_.empty(); }
    // Counts every change of a cell, so a drawn picture knows when to be made again.
    uint32_t revision() const { return revision_; }
    int round() const { return round_; }

    // Counted on demand from the sixteen columns of a segment; the original keeps it and counts again every 4th round.
    SegmentLand segment(int segment) const;

    // The sum of the water on the deck, to see that it is neither lost nor made except at the edges.
    int64_t total_water() const;

    void archive(Archive& a);

    // For tests: a spot as an index, y * 256 + x.
    static int index(int x, int y) { return y * kLandColumns + (x & (kLandColumns - 1)); }

private:
    // A spot on its way to new values (the original's 10-byte records at 0x8786D0).
    struct Target {
        uint8_t x = 0, y = 0;
        int16_t from = 0;    // the height it left
        int16_t ends = 0;    // the round after which it has arrived
        int16_t height = 0;  // where it goes
        uint8_t temperature = 0, humidity = 0;
    };
    static constexpr size_t kMaxTargets = 2500;

    void set_target(Quantity what, int x, int y, float value, bool relative, int delay);
    void settle(int index);
    void pull(int into, int from);
    void enqueue(int index);
    LandCell& cell(int index) { return cells_[static_cast<size_t>(index)]; }
    void set_water(LandCell& c, int water);

    LandTuning tuning_;
    std::vector<LandCell> cells_;
    std::array<int, kLandRows> edge_height_{}, edge_water_{};
    std::vector<Target> targets_;
    std::deque<int> queue_;
    std::vector<uint8_t> queued_;
    int round_ = 0;
    uint32_t revision_ = 0;
};

// How much of each of the nine ground textures a spot with that climate shows, 0 to 255: counted by humidity (dry,
// medium, wet) times three, plus temperature (cold, moderate, hot), the order of the soils folder. The original
// builds a table of 9 x 64 x 64 of these at start (0x5B36B0, read by 0x5AF360): the product of one curve of humidity
// and one of temperature, then the nine shares of a spot scaled to 255 together.
std::array<uint8_t, 9> climate_scores(uint8_t temperature, uint8_t humidity);
// The texture that shows most.
int dominant_climate(uint8_t temperature, uint8_t humidity);

// The height of the drawn land at a point of the deck in model units, between the four corners around it.
inline float ground_height(const Land& land, float x, float y) {
    const int ix = static_cast<int>(std::floor(x / 256)),
              iy = std::max(0, std::min(kLandRows - 2, static_cast<int>(y / 256)));
    const float fx = x / 256 - static_cast<float>(ix), fy = y / 256 - static_cast<float>(iy);
    const auto h = [&](int a, int b) { return static_cast<float>(land.at(a, b).height); };
    return (h(ix, iy) * (1 - fx) + h(ix + 1, iy) * fx) * (1 - fy) +
           (h(ix, iy + 1) * (1 - fx) + h(ix + 1, iy + 1) * fx) * fy;
}

}  // namespace startopia
