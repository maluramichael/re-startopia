#include "world/soundscape.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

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
// ponytail: without the nine climate layers and the water of the bio deck (0x4FF300).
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

}  // namespace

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

    // What belongs to the place comes, the rest goes (0x4FD710).
    for (Sounding& s : sounding_) s.gain = unit(s.gain + (s.place == at ? step : -step));
    sounding_.erase(std::remove_if(sounding_.begin(), sounding_.end(),
                                   [&](const Sounding& s) { return s.place != at && s.gain <= 0; }),
                    sounding_.end());

    // Low down the people are heard, high up the air and what comes through the hull (the SOUND_BUSTLE_LEVEL and
    // SOUND_FOG_LEVEL tunings).
    const float up = altitude(view);
    const float bustle = unit(1 - (up - 0.4f) / 0.35f), air = unit((up - 0.25f) / 0.5f);
    layers_.clear();
    for (const Sounding& s : sounding_) {
        const float level = s.kind == Kind::kHum ? 1 : s.kind == Kind::kBustle ? bustle : air;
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
