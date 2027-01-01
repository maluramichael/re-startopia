// The music and ambient sound of a mission that runs: what world/soundscape asks for, read from the game and played.
#pragma once
#include <array>
#include <future>
#include <iterator>
#include <map>
#include <string>

#include "platform/audio.h"
#include "station_play.h"
#include "world/soundscape.h"

namespace startopia {

// The music's level beside the other sounds, in the missions and in the menus, which have the same stream in the
// original. Measured in two recordings of it: 0.2 to 0.25 of what the panel's sounds have.
constexpr float kMusicVolume = 0.25f;

// The room types with a Loop.TFA and its folder in hi/sfx/facilities, played while such a room works (the exe,
// 0x628060 and 0x6B29B0).
constexpr const char* kRoomLoops[][2] = {{"beer_bar", "beer bar"},
                                         {"berth", "berth"},
                                         {"brig", "brig"},
                                         {"cargo_bay", "cargo bay"},
                                         {"casino", "casino"},
                                         {"charger", "Charger"},
                                         {"cocktail_bar", "Cocktail Bar"},
                                         {"collector", "Collector"},
                                         {"collector_node", "Collector Node"},
                                         {"disco", "Disco"},
                                         {"holosuite", "holosuite"},
                                         {"hotel_one", "one star hotel"},
                                         {"hotel_two", "two star hotel"},
                                         {"hotel_three", "three star hotel"},
                                         {"laboratory", "laboratory"},
                                         {"love_nest", "love nest"},
                                         {"orophux", "orophux"},
                                         {"recycler", "recycler"},
                                         {"rough_bar", "Rough Bar"},
                                         {"satcom", "satcom"},
                                         {"securitycontrol", "SecurityControl"},
                                         {"shop_general", "General Store"},
                                         {"shop_music", "Music Shop"},
                                         {"sick_bay", "sick bay"},
                                         {"slugpartment", "slugpartment"},
                                         {"temple", "temple"},
                                         {"viewing_gallery", "viewing gallery"},
                                         {"workshop", "workshop"},
                                         // The engine has no such rooms yet.
                                         {"army_surplus", "Army Surplus"},
                                         {"computer_shop", "Computer Shop"},
                                         {"curio_gift_shop", "Curio Gift Shop"},
                                         {"sports_shop", "Sports Shop"}};

// Empty, and a line in the log, if it cannot be read: a sound that a copy lacks never ends the game.
Audio load_sound(const std::string& file);

class StationSound {
public:
    // music is the voice the menus play theirs with. A film wants each sound at its picture (wait); else a track is
    // read beside the game, which would stand for a moment.
    StationSound(const std::string& game_dir, Voice& music, uint32_t seed, bool wait);

    // Every pass of the game's loop, time in seconds of the run.
    void update(const StationPlay& station, double time);
    // Before the menus take the voice.
    void leave();
    // Of all sounds but the music, whose voice is the caller's.
    void set_level(float sfx);

private:
    std::string sfx_;
    Voice& music_;
    const bool wait_;
    Soundscape plan_;
    float level_ = 1;
    std::future<Audio> reading_;  // the track that comes next
    Soundscape::Track next_;
    std::map<std::string, Voice> ambient_;
    Voice quake_, meteor_, temple_, stones_, shutters_, film_, tossing_, whirring_;
    std::string film_file_, tossing_file_, whirring_file_;  // what these play
    std::array<Voice, std::size(kRoomLoops)> room_loops_;
    std::map<std::string, Audio> read_;  // ambient sounds read so far
};

}  // namespace startopia
