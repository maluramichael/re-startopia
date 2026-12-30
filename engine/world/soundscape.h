// Music and ambient sound while a mission is played, as the original picks them (Sound::UpdateMusic 0x4FE820). Which
// files sound, from where and how loud; it opens and plays nothing, that is app/station_sound. docs/engine/sound.md.
#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "world/camera.h"
#include "world/land.h"

namespace startopia {

// What the camera looks at on the bio deck: the climate layers and the water are heard by it (0x4FF300).
struct SoundGround {
    float ears = 0;  // from the listener to the land in the middle of the picture
    uint8_t temperature = 128, humidity = 128;
    int water = 0;  // depth
};
// Nothing if the middle of the picture meets no land.
// assumption: the original takes the distance from the land under the mouse pointer, not the one in the middle.
std::optional<SoundGround> sound_ground(const Camera& camera, const Land& land);

// How loud the loop of a room is whose middle lies at x, y in cells: 0 to 1, by its distance from the listener, who
// stands as far before the camera as the camera is high (the exe, 0x5BFA10).
float room_volume(const Camera& camera, float x, float y);

struct SoundView {
    int deck = 0;                                      // 0 sub deck, 1 middle deck, 2 bio deck
    bool exterior = false;                             // the station is looked at from outside (-outside)
    float y = 0, z = 0;                                // of the camera in the grid, z pointing down
    std::optional<SoundGround> ground = std::nullopt;  // on the bio deck
};

class Soundscape {
public:
    // File names are below data/sfx.
    struct Track {
        std::string file;
        double from = 0;  // seconds
        bool loop = false;
    };
    struct Layer {
        std::string file;
        float volume = 0;
        bool loop = true;
    };

    // list is data/sfx/music/music.txt of the game, lines of "deck<n> :<name>".
    Soundscape(const std::string& list, uint32_t seed);

    // What the music voice has to start now, if anything. playing and position (seconds) are of that voice.
    std::optional<Track> music(double time, const SoundView& view, bool playing, double position);
    // The mission's sound ends, for the menu: the tracks keep their places.
    void leave(bool playing, double position);
    // The ambient sounds that sound now. One that is not in the list any more has to stop.
    const std::vector<Layer>& ambience(double time, const SoundView& view);
    // The voice of a one-shot has run out.
    void ended(const std::string& file);

private:
    enum class Kind { kHum, kBustle, kAir, kShot, kGround };
    struct Sounding {
        std::string file;
        Kind kind;
        int place;
        float gain;
        float level = 1;     // of a layer of the ground
        bool wanted = true;  // by what is looked at
    };
    struct Deck {
        std::vector<std::string> tracks;
        int track = -1;    // the one played last
        double saved = 0;  // where it was left
    };
    // The deck in view, or kOutside; kNowhere before the first call and after leave().
    static constexpr int kNowhere = -1, kOutside = 3;
    static int place(const SoundView& view);
    // One of count, not the one before.
    int pick(int count, int before);
    // Climate and water of what is looked at.
    void hear(const SoundGround& ground);
    void keep(bool playing, double position);

    std::array<Deck, 3> decks_;
    double outside_saved_ = 0, next_track_ = 0;
    int music_at_ = kNowhere;

    std::vector<Sounding> sounding_;
    std::vector<Layer> layers_;
    double ambience_time_ = -1, next_shot_ = 0;
    int shot_ = -1;
    std::minstd_rand random_;
};

}  // namespace startopia
