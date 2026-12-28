// The music and ambient sound of a mission that runs: what world/soundscape asks for, read from the game and played.
#pragma once
#include <array>
#include <future>
#include <map>
#include <string>

#include "platform/audio.h"
#include "station_play.h"
#include "world/soundscape.h"

namespace startopia {

// The music's level beside the other sounds, in the missions and in the menus, which have the same stream in the
// original. Measured in two recordings of it: 0.2 to 0.25 of what the panel's sounds have.
constexpr float kMusicVolume = 0.25f;

class StationSound {
public:
    // music is the voice the menus play theirs with. A film wants each sound at its picture (wait); else a track is
    // read beside the game, which would stand for a moment.
    StationSound(const std::string& game_dir, Voice& music, uint32_t seed, bool wait);

    // Every pass of the game's loop, time in seconds of the run.
    void update(const StationPlay& station, double time);
    // Before the menus take the voice.
    void leave();

private:
    std::string sfx_;
    Voice& music_;
    const bool wait_;
    Soundscape plan_;
    std::future<Audio> reading_;  // the track that comes next
    Soundscape::Track next_;
    std::map<std::string, Voice> ambient_;
    Voice quake_, meteor_, temple_, stones_, shutters_;
    std::array<Voice, 4> room_loops_;
    std::map<std::string, Audio> read_;  // ambient sounds read so far
};

}  // namespace startopia
