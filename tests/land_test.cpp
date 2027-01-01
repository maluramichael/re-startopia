// The land of the bio deck: made from a level seed like the original makes it, shaped by the brushes, saved and loaded
// (docs/engine/biodeck.md, "Bio deck land").
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include <re/test.h>

#include "core/archive.h"
#include "core/bytes.h"
#include "gfx/layout.h"
#include "shots.h"
#include "station_play.h"
#include "world/bio_brush.h"
#include "world/class_data.h"
#include "world/exterior.h"
#include "world/hand.h"
#include "world/land.h"
#include "world/mission.h"
#include "world/projection.h"

using namespace startopia;
using re::test::check;

namespace {

// The tuning of mission 1: the "build changers" file of missions/00 sets ALT_SCALER to 70.
LandTuning mission_one() {
    LandTuning t;
    t.alt_scaler = 70;
    return t;
}

uint32_t fingerprint(const Land& land) {
    uint32_t sum = 0x811C9DC5u;
    const auto put = [&sum](unsigned value, int bytes) {
        for (int i = 0; i < bytes; ++i) sum = (sum ^ (value >> (8 * i) & 255)) * 0x01000193u;
    };
    for (int y = 0; y < kLandRows; ++y)
        for (int x = 0; x < kLandColumns; ++x) {
            const LandCell& c = land.at(x, y);
            put(static_cast<uint16_t>(c.height), 2);
            put(c.temperature, 1);
            put(c.humidity, 1);
            put(static_cast<uint16_t>(c.water), 2);
            put(c.murk, 1);
        }
    return sum;
}

void run(Land& land, int rounds) {
    for (int i = 0; i < rounds; ++i) land.step();
}

// The centre of a brush reaches its new value after a few rounds.
constexpr int kSettle = 40;

}  // namespace

// Read from the memory of the running original (mission 1, level seed 0x2A3D5, round 523): all 33 x 256 spots, 1056 of
// them with water. Set STARTOPIA_LAND_DUMP to a dump of the sections (tools/oracle, docs/oracle.md) to compare the
// whole land instead of its fingerprint.
RE_TEST(land_like_the_original) {
    const Land land = Land::generate(kOracleLevelSeed, mission_one());
    check(fingerprint(land) == 0x701f28d6u, "the land of the level seed 0x2A3D5");

    struct Spot {
        int x, y, height, temperature, humidity, water, murk;
    };
    constexpr Spot kSpots[] = {{0, 1, 15, 106, 126, 0, 0},        {5, 8, 363, 85, 136, 0, 0},
                               {100, 16, 634, 38, 179, 0, 0},     {255, 31, 46, 121, 136, 0, 0},
                               {17, 20, -178, 93, 93, 0, 0},      {64, 12, -333, 52, 65, 0, 0},
                               {228, 2, -440, 137, 133, 40, 160}, {226, 3, -506, 163, 137, 106, 255}};
    for (const Spot& s : kSpots) {
        const LandCell& c = land.at(s.x, s.y);
        check(c.height == s.height && c.temperature == s.temperature && c.humidity == s.humidity &&
                  c.water == s.water && c.murk == s.murk,
              "a spot of the land");
    }
    // The ridge of the heights and of the water across the tube, as the original's tables hold it.
    constexpr int kHeights[] = {780,  904,  1027, 1148, 1266, 1378, 1485, 1585, 1678, 1761, 1835,
                                1900, 1953, 1995, 2025, 2043, 2050, 2043, 2025, 1995, 1953};
    for (int row = 0; row < 21; ++row) check(land.edge_height(row) == kHeights[row], "the highest land of a row");
    check(land.edge_water(1) == 1203 && land.edge_water(16) == 4000 && land.edge_water(32) == 900, "the highest water");

    int wet = 0;
    for (int y = 0; y < kLandRows; ++y)
        for (int x = 0; x < kLandColumns; ++x) {
            const LandCell& c = land.at(x, y);
            if (c.water > 0) {
                ++wet;
                check(c.water == kLandWaterLevel - c.height, "water fills a dip up to the sea level");
            }
            check(c.height >= land.tuning().min_height && c.height <= land.edge_height(y), "inside the borders");
        }
    check(wet == 1056, "spots with water");
    // The first row is flat, the last is the first.
    for (int x = 0; x < kLandColumns; ++x) {
        check(land.at(x, 0).height == 0 && land.at(x, 0).temperature == 128, "the first row stays flat");
        check(land.at(x, 32).height == land.at(x, 0).height, "the last row is the first");
    }

    // What the original had counted per segment (0x87E8D4 the nine climates and the wet spots, 0x87EB54 the highest).
    struct Segment {
        int segment;
        std::array<int, 9> climate;
        int wet, top_x, top_y;
    };
    constexpr Segment kSegments[] = {{0, {5579, 2597, 0, 27483, 72274, 0, 7774, 14776, 0}, 0, 12, 7},
                                     {4, {1313, 1601, 0, 7286, 96927, 749, 2052, 11338, 14}, 9180, 79, 10},
                                     {11, {0, 5107, 6416, 185, 50917, 41821, 70, 457, 2085}, 23460, 179, 30},
                                     {15, {0, 280, 0, 2046, 53265, 12597, 3323, 30829, 11844}, 16320, 255, 24}};
    for (const Segment& s : kSegments) {
        const SegmentLand got = land.segment(s.segment);
        check(got.climate == s.climate && got.wet == s.wet && got.top_x == s.top_x && got.top_y == s.top_y,
              "the statistics of segment " + std::to_string(s.segment));
    }

    if (const char* path = std::getenv("STARTOPIA_LAND_DUMP")) {
        std::ifstream file(path, std::ios::binary);
        const std::vector<char> dump((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        static constexpr size_t kHeader = 8, kGrid = 0x88c1e0 - 0x771000;
        check(dump.size() > kHeader + kGrid + 33 * 256 * 8, "a dump of the sections");
        int different = 0;
        for (int i = 0; i < kLandRows * kLandColumns; ++i) {
            const unsigned char* p = reinterpret_cast<const unsigned char*>(dump.data()) + kHeader + kGrid + 8 * i;
            const LandCell& c = land.at(i & 255, i >> 8);
            if (static_cast<int16_t>(p[0] | p[1] << 8) != c.height || p[2] != c.temperature || p[3] != c.humidity ||
                static_cast<int16_t>(p[4] | p[5] << 8) != c.water || p[6] != c.murk)
                ++different;
        }
        check(different == 0, "every spot like the dump");

        const auto read = [&dump](size_t address) {
            const unsigned char* p = reinterpret_cast<const unsigned char*>(dump.data()) + kHeader + address - 0x771000;
            return static_cast<int>(p[0] | p[1] << 8 | p[2] << 16 | static_cast<unsigned>(p[3]) << 24);
        };
        for (int seg = 0; seg < 16; ++seg) {
            const SegmentLand s = land.segment(seg);
            const size_t sums = 0x87E8D4 + 40 * static_cast<size_t>(seg);
            for (size_t i = 0; i < 9; ++i)
                check(s.climate[i] == read(sums + 4 * i), "a climate sum of segment " + std::to_string(seg));
            check(s.wet == read(sums + 36), "the wet spots of segment " + std::to_string(seg));
            const int top = read(0x87EB54 + 4 * static_cast<size_t>(seg));
            check(s.top_x == (top & 255) && s.top_y == (top >> 8 & 31), "the top of segment " + std::to_string(seg));
        }
        // The table itself: 9 layers of 64 humidity x 64 temperature steps.
        const char* table = dump.data() + kHeader + 0xA187AC - 0x771000;
        int off = 0;
        for (int h = 0; h < 64; ++h)
            for (int temperature = 0; temperature < 64; ++temperature) {
                const std::array<uint8_t, 9> scores =
                    climate_scores(static_cast<uint8_t>(temperature * 4), static_cast<uint8_t>(h * 4));
                for (int layer = 0; layer < 9; ++layer)
                    if (static_cast<uint8_t>(table[(layer * 64 + h) * 64 + temperature]) !=
                        scores[static_cast<size_t>(layer)])
                        ++off;
            }
        check(off == 0, "every byte of the climate table");
    }
}

RE_TEST(land_other_seeds_other_land) {
    const Land a = Land::generate(1, mission_one()), b = Land::generate(2, mission_one());
    check(fingerprint(a) != fingerprint(b), "the seed makes the land");
    check(fingerprint(a) == fingerprint(Land::generate(1, mission_one())), "the same seed the same land");
    // A larger ALT_SCALER makes hillier land.
    LandTuning hilly = mission_one();
    hilly.alt_scaler = 200;
    const auto spread = [](const Land& land) {
        int lo = 0, hi = 0;
        for (int y = 0; y < kLandRows; ++y)
            for (int x = 0; x < kLandColumns; ++x)
                lo = std::min<int>(lo, land.at(x, y).height), hi = std::max<int>(hi, land.at(x, y).height);
        return hi - lo;
    };
    check(spread(Land::generate(1, hilly)) > spread(a), "ALT_SCALER shapes the hills");
}

// Each of the four values changes, in both directions, over the rounds the land needs to swell.
RE_TEST(land_brushes_change_every_value) {
    Land land;
    constexpr int x = 40, y = 16;
    const LandCell before = land.at(x, y);
    land.command(x, y, 0x80 | 3 << 2 | 0);  // raise land, size 4
    check(land.at(x, y).height == before.height, "the land does not jump");
    check(!land.settled(), "it is on its way");
    run(land, kSettle);
    check(land.settled(), "it has arrived");
    const int risen = land.at(x, y).height;
    check(risen > before.height, "land raised");
    // Tuning: 4 x 7 at the middle of the brush.
    check(risen == 28, "the middle rises by size x LAND_VIOLENCE_HEIGHT");
    // Land that rises cools and dries: height / scaler into temperature (-10) and humidity (40).
    check(land.at(x, y).temperature < before.temperature, "higher land is colder");
    check(land.at(x, y).humidity >= before.humidity, "higher land is not wetter");
    check(land.at(x + 3, y).height > 0 && land.at(x + 3, y).height < risen, "the rim rises less");
    check(land.at(x + 30, y).height == 0, "far away nothing changes");

    land.command(x, y, 0x00 | 3 << 2);  // lower land, size 4
    run(land, kSettle);
    check(land.at(x, y).height == 0, "land lowered");

    const int cold = land.at(x, y).temperature;
    land.command(x, y, 0x80 | 3 << 2 | 3);  // temperature up
    run(land, kSettle);
    check(land.at(x, y).temperature > cold, "warmer");
    land.command(x, y, 0x00 | 3 << 2 | 3);
    land.command(x, y, 0x00 | 3 << 2 | 3);
    run(land, kSettle);
    check(land.at(x, y).temperature < cold, "colder");

    const int damp = land.at(x, y).humidity;
    land.command(x, y, 0x80 | 3 << 2 | 2);  // humidity up
    run(land, kSettle);
    check(land.at(x, y).humidity > damp, "moister");
    land.command(x, y, 0x00 | 3 << 2 | 2);
    land.command(x, y, 0x00 | 3 << 2 | 2);
    run(land, kSettle);
    check(land.at(x, y).humidity < damp, "drier");

    land.command(x, y, 0x80 | 1 << 2 | 1);  // water, size 2
    check(land.total_water() == 2 * 52, "water of size x LAND_VIOLENCE_WATER");
    run(land, kSettle);
    check(land.total_water() == 2 * 52, "water is not lost on flat land");
    land.command(x, y, 0x00 | 3 << 2 | 1);  // take water away
    check(land.total_water() <= 2 * 52, "and taken away");
}

RE_TEST(land_smooth_brush_evens_out) {
    Land land;
    for (int i = 0; i < 6; ++i) land.command(40, 16, 0x80 | 7 << 2);  // a hill of size 8
    run(land, kSettle);
    const int hill = land.at(40, 16).height;
    check(hill > 100 && land.at(46, 16).height < hill, "a hill");
    int steepest = 0;
    for (int x = 34; x < 46; ++x)
        steepest = std::max(steepest, std::abs(land.at(x + 1, 16).height - land.at(x, 16).height));
    // Smoothing at the foot slides the spots towards what the middle of the brush has.
    for (int i = 0; i < 3; ++i) {
        land.command(40, 16, 0x40 | 7 << 2);
        run(land, kSettle);
    }
    int after = 0;
    for (int x = 34; x < 46; ++x) after = std::max(after, std::abs(land.at(x + 1, 16).height - land.at(x, 16).height));
    check(after < steepest, "smoothing makes the slope gentler");
    check(land.at(40, 16).height == hill, "the middle of the brush stays");
}

RE_TEST(land_brushes_respect_borders) {
    Land land;
    // Raise and raise: the land stops at the highest a row may have; lower: at the lowest.
    for (int i = 0; i < 60; ++i) land.command(10, 1, 0x80 | 7 << 2);
    run(land, kSettle);
    check(land.at(10, 1).height == land.edge_height(1), "the edge of the tube is the highest land");
    for (int i = 0; i < 400; ++i) land.command(10, 16, 0x00 | 7 << 2);
    run(land, kSettle);
    check(land.at(10, 16).height == land.tuning().min_height, "the lowest land");
    for (int i = 0; i < 200; ++i) land.command(10, 16, 0x80 | 7 << 2 | 3);
    run(land, kSettle);
    check(land.at(10, 16).temperature == 255, "temperature stops at 255");
    for (int i = 0; i < 400; ++i) land.command(10, 16, 0x00 | 7 << 2 | 2);
    run(land, kSettle);
    check(land.at(10, 16).humidity == 0, "humidity stops at 0");
    // The brush reaches around the end of the ring and not past the first or last row.
    Land ring;
    ring.command(0, 16, 0x80 | 3 << 2);
    ring.command(5, 0, 0x80 | 3 << 2);
    run(ring, kSettle);
    check(ring.at(255, 16).height > 0 && ring.at(1, 16).height > 0, "around the ring");
    check(ring.at(5, 0).height > 0 && ring.at(5, 32).height == 0, "the rows are not wrapped");
    // Nothing happens outside the deck.
    ring.brush(Land::Quantity::kHeight, 3, 40, 3, 1);
    ring.brush(Land::Quantity::kHeight, 3, -2, 3, 1);
    check(ring.settled(), "no change outside the deck");
}

RE_TEST(land_water_runs_downhill) {
    Land land;
    // A pit at x = 100 in the middle of the tube, water poured next to it.
    for (int i = 0; i < 30; ++i) land.command(100, 16, 0x00 | 7 << 2);
    run(land, kSettle);
    const int pit = land.at(100, 16).height;
    check(pit < -300, "a pit");
    land.add_water(104, 16, 400);
    const int64_t poured = land.total_water();
    check(poured == 400, "the water that was poured");
    run(land, 200);
    check(land.at(100, 16).water > 0, "water finds the pit");
    check(land.at(104, 16).water < 400, "and leaves the spot");
    check(land.total_water() == poured, "and none of it is lost");
    // At rest the surface of the water is level to within a unit: it only runs where the difference is two or more.
    run(land, 400);
    for (int x = 90; x < 110; ++x) {
        const LandCell& a = land.at(x, 16);
        const LandCell& b = land.at(x + 1, 16);
        if (a.water > 0 && b.water > 0)
            check(std::abs((a.height + a.water) - (b.height + b.water)) <= 1, "level water");
    }
    check(land.settled(), "the water comes to rest");
}

RE_TEST(land_save_and_load) {
    Land land = Land::generate(7, mission_one());
    land.command(30, 10, 0x80 | 4 << 2);
    land.command(60, 20, 0x80 | 2 << 2 | 3);
    land.add_water(80, 5, 300);
    run(land, 3);  // half way: targets and water are on their way
    check(!land.settled(), "on its way");
    Bytes saved;
    Archive out(saved);
    land.archive(out);
    Land loaded(mission_one());
    Reader in(saved);
    Archive reading(in);
    loaded.archive(reading);
    check(fingerprint(loaded) == fingerprint(land) && loaded.round() == land.round(), "the same land");
    run(land, 50);
    run(loaded, 50);
    check(fingerprint(loaded) == fingerprint(land), "and the same later");
    check(loaded.settled() == land.settled(), "at rest alike");
    // A save cut short is refused.
    saved.resize(saved.size() / 2);
    bool refused = false;
    try {
        Land cut(mission_one());
        Reader bad(saved);
        Archive broken(bad);
        cut.archive(broken);
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "a cut save is refused");
}

// The ground textures follow the climate like the table in the original's memory: spots read from it.
RE_TEST(land_climate_picks_the_soil) {
    // Layers count by humidity (dry, medium, wet) times three plus temperature (cold, moderate, hot).
    check(dominant_climate(0, 0) == 0 && dominant_climate(128, 0) == 1 && dominant_climate(255, 0) == 2, "dry");
    check(dominant_climate(0, 128) == 3 && dominant_climate(128, 128) == 4 && dominant_climate(255, 128) == 5,
          "medium");
    check(dominant_climate(0, 255) == 6 && dominant_climate(128, 255) == 7 && dominant_climate(255, 255) == 8, "wet");
    // Between two climates both show: temperature 160 (step 40), humidity 80 (step 20) in the original's table.
    const std::array<uint8_t, 9> mix = climate_scores(160, 80);
    check(mix == std::array<uint8_t, 9>{0, 68, 1, 0, 182, 3, 0, 0, 0}, "the mix of layers");
    int most = 0;
    for (const uint8_t w : mix) most = std::max<int>(most, w);
    check(most == mix[4], "the strongest of them");
}

// The bio deck seen from inside the hull: the land shows, follows the brush and is drawn the same every time.
RE_TEST_DATA(land_bio_deck_picture) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    const Exterior hull(dir, start);
    World world(dir, 1, start, kOracleLevelSeed);
    Camera camera;
    camera.use_bio_limits(true);
    camera.position = {2056, 7900, -3000};
    camera.pitch = 250;
    Image bare(kSceneWidth, kSceneHeight), land(kSceneWidth, kSceneHeight), again(kSceneWidth, kSceneHeight);
    draw_scene(hull.view(camera, 0), bare);
    draw_scene(hull.view(camera, 0, &world.land()), land);
    draw_scene(hull.view(camera, 0, &world.land()), again);
    const auto differing = [](const Image& a, const Image& b) {
        int count = 0;
        for (size_t i = 0; i < a.px.size(); ++i) count += a.px[i] != b.px[i];
        return count;
    };
    check(differing(bare, land) > 20000, "the land fills much of the picture");
    check(land.px == again.px, "the same land the same picture");
    // A brush on the deck in front of the camera: a pit with water.
    for (int i = 0; i < 40; ++i) world.land().command(8, 20, 0x00 | 7 << 2);
    run(world.land(), 80);
    Image pit(kSceneWidth, kSceneHeight);
    draw_scene(hull.view(camera, 0, &world.land()), pit);
    check(differing(land, pit) > 300, "the land the brush made is seen");
    keep_shot("biodeck", land, "write bio deck");
    keep_shot("biodeck-pit", pit, "write bio deck");
}

// A crater of the lowest height lies just above the hull's floor plates, and their flat middles stick out of the bent
// deck: where the land is drawn, they are not.
RE_TEST_DATA(land_bio_deck_crater_without_hull_floor) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    const Exterior hull(dir, start);
    Land land;
    land.crater(8, 20, 8);
    run(land, kSettle);
    check(land.at(8, 20).height == land.tuning().min_height, "as deep as land can be");
    Camera camera;
    camera.use_bio_limits(true);
    camera.position = {2056, 7900, -3000};
    camera.pitch = 250;
    std::map<std::string, Image> textures;
    const Image& plates = load_texture(textures, dir + "/data/", dir + "/" + start.torus + "/", "nanofloor.tga");
    const auto floors = [&plates](const std::vector<Triangle>& seen) {
        int count = 0;
        for (const Triangle& t : seen) count += t.texture->px == plates.px;
        return count;
    };
    check(floors(hull.view(camera, 0)) > 0, "without land the floor is there");
    RingHolders all;  // the floor stays in segments that nobody holds
    all.bio.fill(1);
    const std::vector<Triangle> seen = hull.view(camera, 0, &land, all);
    check(floors(seen) == 0, "no floor plate where the land is drawn");
    if (shots_folder()) {
        Image picture(kSceneWidth, kSceneHeight);
        draw_scene(seen, picture);
        keep_shot("biodeck-crater", picture, "write the crater");
    }
}

// A held segment has the whole hull and land, one that nobody holds the derelict hull, its floor and no land. The lower
// skin goes by the decks below.
RE_TEST_DATA(land_bio_deck_follows_the_holders) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    const Exterior hull(dir, start);
    const Land land;
    Camera camera;
    camera.go_outside();
    camera.position.x = 1.5f * 4096;  // before the second segment
    std::map<std::string, Image> textures;
    const std::string data = dir + "/data/", torus = dir + "/" + start.torus + "/";
    // The textures in question: the upper skin whole and derelict, the lower one whole, floor and land.
    const Image &skin = load_texture(textures, data, torus, "greeble02.tga"),
                &wreck = load_texture(textures, data, torus, "greeble02 messed.tga"),
                &lower = load_texture(textures, data, torus, "greeble.tga"),
                &plates = load_texture(textures, data, torus, "nanofloor.tga");
    std::vector<const Image*> soils;
    for (const char* soil :
         {"colddry", "moddry", "hotdry", "coldmed", "modmed", "hotmed", "coldwet", "modwet", "hotwet"})
        soils.push_back(&load_texture(textures, data, data + "soils/", std::string(soil) + ".tga"));
    struct Seen {
        int whole = 0, derelict = 0, lower = 0, floor = 0, land = 0;
        Image picture{kSceneWidth, kSceneHeight};
    };
    const auto look = [&](const RingHolders& holders) {
        const std::vector<Triangle> triangles = hull.view(camera, 0, &land, holders);
        std::map<const Image*, int> count;
        for (const Triangle& t : triangles) ++count[t.texture];
        Seen out;
        for (const auto& [texture, n] : count) {
            if (texture->px == skin.px) out.whole += n;
            if (texture->px == wreck.px) out.derelict += n;
            if (texture->px == lower.px) out.lower += n;
            if (texture->px == plates.px) out.floor += n;
            for (const Image* soil : soils)
                if (texture->px == soil->px) out.land += n;
        }
        draw_scene(triangles, out.picture);
        return out;
    };
    RingHolders nobody, second, skin_only, rival;
    nobody.bio = {}, nobody.below = {};
    second.bio[1] = 1, second.below[1] = true;
    skin_only.below[1] = true;
    rival.bio[1] = 2, rival.below[1] = true;
    const Seen none = look(nobody), one = look({}), two = look(second), other = look(rival), below = look(skin_only);

    check(none.whole == 0 && none.lower == 0 && none.derelict > 0, "without a holder all is derelict");
    check(none.land == 0 && none.floor > 0, "without a holder there is the floor and no land");
    check(one.whole > 0 && one.derelict < none.derelict, "the first segment is whole, its neighbours are derelict");
    check(one.land > 0 && one.floor > 0 && one.floor < none.floor, "land in the first segment, the floor beside it");
    check(two.whole > one.whole && two.lower > one.lower && two.derelict < one.derelict, "a bought segment is whole");
    check(two.land > one.land && two.floor < one.floor, "land and no floor in a bought segment");
    check(other.whole == two.whole && other.land == two.land, "another administrator's segment likewise");
    check(below.lower == two.lower && below.whole == one.whole && below.land == one.land,
          "the lower skin follows the decks below");
    keep_shot("biodeck-holders-1", one.picture), keep_shot("biodeck-holders-2", two.picture);

    // From inside the first segment towards the second: the lamps of the lock panels between them.
    camera.use_bio_limits(true);
    camera.position = {2500, 4096, -1500};
    camera.yaw = 1536, camera.pitch = 120;
    const Image &red = load_texture(textures, data, torus, "red.tga"),
                &green = load_texture(textures, data, torus, "green.tga");
    const auto lamps = [&](const RingHolders& holders, const Image& lamp) {
        int count = 0;
        for (const Triangle& t : hull.view(camera, 0, &land, holders)) count += t.texture->px == lamp.px;
        return count;
    };
    check(lamps({}, red) > 0 && lamps({}, green) == 0, "the bulkhead to nobody's segment is locked");
    check(lamps(rival, red) > 0 && lamps(rival, green) == 0, "the one to another administrator's too");
    check(lamps(second, green) > 0, "the one between two segments of one holder is open");
}

// The world's spans as the picture asks for them.
RE_TEST_DATA(land_holder_of_a_segment) {
    const std::string dir = game_dir + "/app";
    World world(dir, 1, load_mission(dir, 1), kOracleLevelSeed);
    check(world.holder_of(Deck::kBio, 0) == 1 && world.holder_of(Deck::kBio, 1) == 0, "the first one at the start");
    check(world.holder_of(Deck::kBio, 15) == 0, "not the one before it");
    world.energy.stored = 1000000;
    world.offer_segment(1), world.offer_segment(-1);
    check(world.open_segment(Deck::kBio, 1) && world.open_segment(Deck::kBio, -1), "both neighbours are bought");
    check(world.holder_of(Deck::kBio, 1) == 1 && world.holder_of(Deck::kBio, 15) == 1, "both are the player's");
    check(world.holder_of(Deck::kSub, 1) == 0, "deck by deck");
}

// What the drawer is set to is the byte Land::command takes: tool, size, and raise or smooth.
RE_TEST(land_brush_command) {
    BioBrush brush;
    check(!brush.tool && brush.size == 1, "no tool and the second size to begin with");
    brush.tool = BioBrush::Tool::kHumidity, brush.size = 3;
    check(brush.command(true) == (0x80 | 3 << 2 | 2) && brush.command(false) == (3 << 2 | 2), "raise and lower");
    check(brush.smooth_command() == (0xC0 | 3 << 2 | 2), "smooth");
    Land land;
    const int before = land.at(30, 16).humidity;
    land.command(30, 16, brush.command(true));
    run(land, kSettle);
    check(land.at(30, 16).humidity > before, "the brush moistens the land");
}

// The game on the bio deck: the drawer under the display has the brush, a click with a tool raises the land under the
// pointer, the other button lowers it, and with the lock shut neither does anything.
RE_TEST_DATA(land_the_brush_in_the_game) {
    StationPlay station(game_dir + "/app", 1);
    station.set_layout(make_layout(640, 480, 0, true, false));
    const Layout& l = station.layout();
    const auto click = [&](const Rect& r) {
        const re::ViewRect on = l.place(r);
        station.point(on.x + on.w / 2, on.y + on.h / 2);
        station.press();
        station.release();
    };
    check(!station.panel.widget("osdbiodeckland"), "no drawer on the sub deck");
    // Mission 1 keeps the bio deck shut: the test goes there by itself.
    station.deck = Deck::kBio;
    station.camera.use_bio_limits(true);
    station.camera.position = {2056, 7900, -3000};
    station.camera.pitch = 250;
    const Frame frame = station.view(0, false);
    check(frame.triangles.size() > 5000, "the land and the hull are drawn");
    check(station.panel.widget("osdbiodeckland").has_value(), "the drawer is out");

    const Land& land = station.world.land();
    Land before = land;
    // The greatest rise and the greatest fall of a spot since `before`.
    const auto moved = [&] {
        for (int i = 0; i < 60; ++i) station.world.step();
        std::array<int, 2> most{};
        for (int y = 0; y < kLandRows; ++y)
            for (int x = 0; x < kLandColumns; ++x) {
                const int by = land.at(x, y).height - before.at(x, y).height;
                most = {std::max(most[0], by), std::min(most[1], by)};
            }
        before = land;
        return most;
    };
    // A spot in the middle of the picture, away from the drawer.
    const auto over_land = [&] {
        station.point(static_cast<int>(l.x + 400 * l.scale), static_cast<int>(l.y + 300 * l.scale));
    };
    moved();  // whatever the water still does
    over_land();
    station.press();
    station.release();
    check(moved()[0] == 0, "without a tool a click leaves the land");

    click(station.panel.brush_button(0));
    click(station.panel.brush_button(8));
    check(station.panel.brush().tool == BioBrush::Tool::kLand && station.panel.brush().size == 3, "land, the widest");
    over_land();
    for (int i = 0; i < 3; ++i) station.press(), station.release();
    check(moved()[0] > 0, "a click raises the land");
    over_land();
    for (int i = 0; i < 3; ++i) station.cancel(), station.release_cancel();
    check(moved()[1] < 0, "the other button lowers it");

    // A held button keeps its stroke, and both together smooth, whichever came first.
    const BioBrush& brush = station.panel.brush();
    check(!station.stroke(), "no button, no stroke");
    station.press();
    check(station.stroke() == brush.command(true), "the left button held raises");
    station.cancel();
    check(station.stroke() == brush.smooth_command(), "left, then right: smooth");
    station.release_cancel();
    check(station.stroke() == brush.command(true), "right let go: raising again");
    station.release();
    check(!station.stroke(), "both let go");
    station.cancel();
    check(station.stroke() == brush.command(false), "the right button held lowers");
    station.press();
    check(station.stroke() == brush.smooth_command(), "right, then left: smooth");
    station.release();
    check(station.stroke() == brush.command(false), "left let go: lowering again");
    station.release_cancel();
    moved();

    // A press on the display starts no stroke over the land.
    const re::ViewRect tool = l.place(station.panel.brush_button(0));
    station.point(tool.x + tool.w / 2, tool.y + tool.h / 2);
    station.press();
    over_land();
    check(!station.stroke(), "the display was pressed, not the land");
    station.release();

    click(station.panel.brush_button(4));
    check(!station.panel.brush().tool, "the lock puts the brush away");
    over_land();
    station.press();
    station.release();
    station.cancel();
    station.release_cancel();
    check(!station.stroke() && moved()[0] == 0, "and the land stays");
}
