#include "world/soundscape.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

#include "world/hand.h"
#include "world/projection.h"

namespace startopia {
namespace {

// The music looks every 5 s for a track that has run out, and so does the draw of a one-shot (0x4FEE10).
constexpr double kLook = 5;
// The original seeks in steps of 10 s, one entry of the track's .TFB.
constexpr double kSeekStep = 10;
// Seconds a layer takes to come and to go. assumption: the original steps by 0.1 each pass of its main loop (0x4FD710),
// whose rate is the computer's.
constexpr float kFade = 0.4f;

const char* const kOutsideTrack = "music/outside.TFA";

// The ambient sounds of a deck (0x4FD420 to 0x4FD5F0), below hi/sfx/ambience; nullptr where it has none.
struct Ambient {
    const char *hum, *bustle, *air;
    std::array<const char*, 4> shots;
};
constexpr Ambient kAmbient[3] = {
    {"techdeck/BACKGROUNDHUM",
     "techdeck/BUSTLE",
     "techdeck/SHIPAMB2LOOP",
     {"techdeck/BREATHE", "techdeck/SPACEFX1", "techdeck/SPACEFX2", "techdeck/WAVE1"}},
    {"fundeck/BACKGROUNDHUM",
     "fundeck/BUSTLE",
     "fundeck/AIRCONAMB1",
     {"fundeck/AMBFX1", "fundeck/SPACEFX2", "fundeck/spacefx3", nullptr}},
    {"biodeck/BACKGROUNDHUM",
     nullptr,
     nullptr,
     {"biodeck/BIOBACK1", "biodeck/BIOBACK2", "biodeck/bioback3", "biodeck/bioback4"}},
};

// The climate layers of the bio deck, in the order of climate_scores (0x4FDC50), and its water.
constexpr const char* kClimate[9] = {"biodeck/COLDDRY", "biodeck/MEDDRY", "biodeck/HOTDRY",
                                     "biodeck/COLDMED", "biodeck/MEDMED", "biodeck/HOTMED",
                                     "biodeck/coldwet", "biodeck/medwet", "biodeck/hotwet"};
const char* const kWater = "biodeck/WATER";

std::string ambient_file(const char* name) {
    return std::string("hi/sfx/ambience/") + name + ".TFA";
}

float unit(float value) {
    return std::max(0.0f, std::min(1.0f, value));
}

// How far up the camera is, 0 at 100 above the floor and 1 at 2400 (0x4FF1F0).
float altitude(const SoundView& view) {
    return (-view.z - 100) / 2300;
}

// How loud the ground is so far from the ears (SOUND_BIO_DECK_BUSTLE_LEVEL_DISTANCE_MIN and _MAX,
// SOUND_BIO_DECK_MIN_BUSTLE_VOLUME_LEVEL). Between the two it climbs instead of falling: so does the original.
float ground_level(float distance) {
    if (distance <= 150) return 1;
    return distance >= 300 ? 0.2f : std::min(1.0f, (distance - 150) / 150 + 0.2f);
}

// From the camera to the listener, who is up to EARS_IN_FRONT_OF_NOSE ahead of it, the higher that is (0x5BFA10).
Vec3 to_ears(const Camera& camera) {
    const Vec3 eye = camera.position, ray = camera.forward();
    const float ahead = unit((-eye.z - 500) / 1000) * 3000;
    return {ray.x * ahead, std::max(0.0f, std::min(8192.0f, eye.y + ray.y * ahead)) - eye.y,
            std::max(-2000.0f, std::min(0.0f, eye.z + ray.z * ahead)) - eye.z};
}

}  // namespace

// assumption: the original leaves the falloff to its 3D sound; full up to six cells here, gone at sixteen.
float room_volume(const Camera& camera, float x, float y) {
    const Vec3 eye = camera.position, ears = to_ears(camera);
    const float dx = beside(x * 256, eye.x) - eye.x - ears.x, dy = y * 256 - eye.y - ears.y, dz = -eye.z - ears.z;
    return unit((4096 - std::sqrt(dx * dx + dy * dy + dz * dz)) / (4096 - 1536));
}

std::optional<SoundGround> sound_ground(const Camera& camera, const Land& land) {
    const Vec3 eye = camera.position, ray = camera.forward();
    const Vec3 to = to_ears(camera);
    const float ears = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z);

    // Along the ray through the middle of the picture until it is below the land; the deck is a cylinder around the
    // station's axis (world/hand.cpp, pick). ponytail: in steps of an eighth of a cell, no nearer look at the last one.
    const auto cell = [&](const Vec3& at) -> const LandCell& {
        return land.at(static_cast<int>(std::floor(at.x / 256)), static_cast<int>(at.y / 256));
    };
    std::optional<Vec3> water;
    const float centre = eye.z + kRingRadius;
    // 30000: ten times the ears, further off nothing is heard.
    for (int step = 0; step * 32 < 30000; ++step) {
        const float t = static_cast<float>(step * 32);
        const float x = t * ray.x, z = centre + t * ray.z;
        const Vec3 at{eye.x + std::atan2(x, z) * kRingRadius, eye.y + t * ray.y, 0};
        if (at.y < 0 || at.y >= 8192) continue;
        const float height = kRingRadius - std::sqrt(x * x + z * z), floor = ground_height(land, at.x, at.y);
        const int depth = cell(at).water;
        if (!water && depth > 3 && height <= floor + static_cast<float>(depth)) water = at;
        if (height > floor) continue;
        // In water the spot looked at is on its surface.
        const LandCell& seen = cell(depth > 3 && water ? *water : at);
        return SoundGround{t - ears, seen.temperature, seen.humidity, seen.water};
    }
    return std::nullopt;
}

Soundscape::Soundscape(const std::string& list, uint32_t seed) : random_(seed) {
    std::istringstream lines(list);
    for (std::string line; std::getline(lines, line);) {
        const size_t colon = line.find(':');
        if (line.compare(0, 4, "deck") != 0 || colon == std::string::npos) continue;
        const int deck = std::atoi(line.c_str() + 4);
        const size_t first = line.find_first_not_of(" \t", colon + 1), last = line.find_last_not_of(" \t\r");
        if (deck < 0 || deck > 2 || first == std::string::npos) continue;
        std::string name = line.substr(first, last + 1 - first);
        // "AmbTech4.wav" and "DarkSide22k" both mean the .TFA of that name.
        name = name.substr(0, name.rfind('.'));
        decks_[static_cast<size_t>(deck)].tracks.push_back("music/" + name + ".TFA");
    }
}

// Outside is space: the exterior view, and on the bio deck a camera that has left the tube (0x4FDCF0, with the circle
// of CAMERA_BIODECK_YCENTRE and the two CAMERA_BIODECK_RADIUS tunings).
int Soundscape::place(const SoundView& view) {
    if (view.exterior) return kOutside;
    const float height = view.z + 200, across = view.y - 4096, radius = (3685.0f + 4570.0f) / 2;
    if (view.deck == 2 && height * height + across * across > radius * radius) return kOutside;
    return std::max(0, std::min(2, view.deck));
}

int Soundscape::pick(int count, int before) {
    int index = static_cast<int>(random_() % static_cast<uint32_t>(count));
    if (index == before && count > 1) index = (index + 1) % count;
    return index;
}

void Soundscape::hear(const SoundGround& ground) {
    const float loud = ground_level(ground.ears);
    const auto want = [&](const char* name, float level) {
        const std::string file = ambient_file(name);
        auto at = std::find_if(sounding_.begin(), sounding_.end(), [&](const Sounding& s) { return s.file == file; });
        if (at == sounding_.end()) at = sounding_.insert(at, {file, Kind::kGround, 2, 0});
        at->level = level;
        at->wanted = true;
    };
    // SOUND_WATER_FADEIN_MIN_DEPTH and _MAX_DEPTH.
    const float wet = unit(static_cast<float>(ground.water - 50) / 350);
    if (wet > 0) want(kWater, wet * loud);
    // Every climate the spot has something of, all alike. The original leaves them as they were over deep water; here
    // they go.
    if (wet >= 1) return;
    const std::array<uint8_t, 9> scores = climate_scores(ground.temperature, ground.humidity);
    for (size_t i = 0; i < 9; ++i)
        if (scores[i] > 0) want(kClimate[i], (1 - wet) * loud);
}

void Soundscape::keep(bool playing, double position) {
    if (!playing || music_at_ == kNowhere) return;
    if (music_at_ == kOutside)
        outside_saved_ = position;
    else
        decks_[static_cast<size_t>(music_at_)].saved = position;
}

std::optional<Soundscape::Track> Soundscape::music(double time, const SoundView& view, bool playing, double position) {
    const int at = place(view);
    const bool moved = at != music_at_;
    if (moved) {
        keep(playing, position);
        music_at_ = at;
    } else if (at == kOutside || time < next_track_ || playing) {
        return std::nullopt;
    }
    next_track_ = time + kLook;
    const auto step = [](double seconds) { return std::floor(seconds / kSeekStep) * kSeekStep; };
    if (at == kOutside) return Track{kOutsideTrack, step(outside_saved_), true};
    Deck& deck = decks_[static_cast<size_t>(at)];
    if (deck.tracks.empty()) return std::nullopt;
    // A deck that was left goes on where it was; otherwise a new track.
    const double from = moved ? deck.saved : 0;
    if (from == 0 || deck.track < 0) deck.track = pick(static_cast<int>(deck.tracks.size()), deck.track);
    deck.saved = 0;
    return Track{deck.tracks[static_cast<size_t>(deck.track)], step(from), false};
}

void Soundscape::leave(bool playing, double position) {
    keep(playing, position);
    music_at_ = kNowhere;
    sounding_.clear();
    layers_.clear();
    ambience_time_ = -1;
}

const std::vector<Soundscape::Layer>& Soundscape::ambience(double time, const SoundView& view) {
    const int at = place(view);
    const bool first = ambience_time_ < 0;
    const float step = first ? 0 : static_cast<float>(std::min(0.1, time - ambience_time_)) / kFade;
    ambience_time_ = time;
    if (first) next_shot_ = time + kLook;

    if (at != kOutside) {
        const Ambient& deck = kAmbient[at];
        const std::pair<const char*, Kind> loops[] = {
            {deck.hum, Kind::kHum}, {deck.bustle, Kind::kBustle}, {deck.air, Kind::kAir}};
        for (const auto& [name, kind] : loops) {
            if (!name) continue;
            const std::string file = ambient_file(name);
            if (std::none_of(sounding_.begin(), sounding_.end(), [&](const Sounding& s) { return s.file == file; }))
                sounding_.push_back({file, kind, at, 0});
        }
    }
    if (time >= next_shot_) {
        next_shot_ = time + kLook;
        // Only one at a time.
        if (at != kOutside &&
            std::none_of(sounding_.begin(), sounding_.end(), [](const Sounding& s) { return s.kind == Kind::kShot; })) {
            const auto& shots = kAmbient[at].shots;
            const int count = static_cast<int>(std::count_if(shots.begin(), shots.end(), [](auto* s) { return s; }));
            shot_ = pick(count, shot_);
            sounding_.push_back({ambient_file(shots[static_cast<size_t>(shot_)]), Kind::kShot, at, 1});
        }
    }

    for (Sounding& s : sounding_)
        if (s.kind == Kind::kGround) s.wanted = false;
    if (at == 2 && view.ground) hear(*view.ground);

    // What belongs to the place comes, the rest goes (0x4FD710).
    const auto here = [&](const Sounding& s) { return s.place == at && s.wanted; };
    for (Sounding& s : sounding_) s.gain = unit(s.gain + (here(s) ? step : -step));
    sounding_.erase(
        std::remove_if(sounding_.begin(), sounding_.end(), [&](const Sounding& s) { return !here(s) && s.gain <= 0; }),
        sounding_.end());

    // Low down the people are heard, high up the air and what comes through the hull (the SOUND_BUSTLE_LEVEL and
    // SOUND_FOG_LEVEL tunings).
    const float up = altitude(view);
    const float bustle = unit(1 - (up - 0.4f) / 0.35f), air = unit((up - 0.25f) / 0.5f);
    layers_.clear();
    for (const Sounding& s : sounding_) {
        const float level = s.kind == Kind::kHum      ? 1
                            : s.kind == Kind::kGround ? s.level
                            : s.kind == Kind::kBustle ? bustle
                                                      : air;
        layers_.push_back({s.file, s.gain * level, s.kind != Kind::kShot});
    }
    return layers_;
}

void Soundscape::ended(const std::string& file) {
    sounding_.erase(std::remove_if(sounding_.begin(), sounding_.end(),
                                   [&](const Sounding& s) { return s.kind == Kind::kShot && s.file == file; }),
                    sounding_.end());
}

}  // namespace startopia
