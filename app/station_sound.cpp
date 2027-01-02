#include "station_sound.h"

#include <algorithm>
#include <chrono>
#include <exception>

#include <re/log.h>

#include "platform/files.h"

namespace startopia {
namespace {

std::string music_list(const std::string& sfx) {
    try {
        const Bytes list = read_file(sfx + "music/music.txt");
        return std::string(list.begin(), list.end());
    } catch (const std::exception& e) {
        re::log_line("no music: %s", e.what());
        return {};
    }
}

}  // namespace

Audio load_sound(const std::string& file) {
    try {
        return decode_tfa(read_file(file));
    } catch (const std::exception& e) {
        re::log_line("%s: %s", file.c_str(), e.what());
        return {};
    }
}

StationSound::StationSound(const std::string& game_dir, Voice& music, uint32_t seed, bool wait)
    : sfx_(game_dir + "/data/sfx/"), music_(music), wait_(wait), plan_(music_list(sfx_), seed) {}

void StationSound::update(const StationPlay& station, double time) {
    SoundView view{static_cast<int>(station.deck), station.exterior != nullptr, station.camera.position.y,
                   station.camera.position.z};
    if (station.deck == Deck::kBio && !view.exterior) view.ground = sound_ground(station.camera, station.world.land());
    const bool reading = reading_.valid();
    if (const auto track =
            plan_.music(time, view, reading || music_.playing(), reading ? next_.from : music_.played())) {
        // As in the original a hard cut.
        music_.stop();
        next_ = *track;
        reading_ = std::async(wait_ ? std::launch::deferred : std::launch::async, load_sound, sfx_ + next_.file);
    }
    if (reading_.valid() && reading_.wait_for(std::chrono::seconds(0)) != std::future_status::timeout) {
        re::log_line("music: %s from %.0f s", next_.file.c_str(), next_.from);
        music_.play(reading_.get(), next_.loop, next_.from);
        music_.set_volume(kMusicVolume);
    }

    // The exe, 0x5BF880: the quake is heard as long as the picture trembles, as loud as it does; 0x411250: a meteor as
    // long as it falls.
    const auto loop = [&](Voice& voice, const char* file, float volume, float pitch = 1) {
        if (volume <= 0) return voice.stop();
        if (!voice.playing()) {
            auto [read, unread] = read_.try_emplace(file);
            if (unread) read->second = load_sound(sfx_ + file);
            voice.play(read->second, true);
        }
        voice.set_volume(std::min(1.0f, volume)), voice.set_pitch(pitch);
    };
    loop(quake_, "hi/sfx/system/starquake.TFA", station.quake_volume());
    loop(meteor_, "hi/sfx/system/meteor1.TFA", station.meteor_volume());
    loop(temple_, "hi/sfx/facilities/temple/temple.TFA", station.temple_volume());
    loop(stones_, "hi/sfx/facilities/temple/StoneLoop.TFA", station.stone_volume());
    loop(shutters_, "hi/sfx/facilities/viewing gallery/DoorMoving.TFA", station.shutter_volume());
    for (size_t i = 0; i < room_loops_.size(); ++i) {
        const auto [room, folder] = kRoomLoops[i];
        const std::string file = std::string("hi/sfx/facilities/") + folder + "/Loop.TFA";
        const StationPlay::RoomLoop wanted = station.room_loop(room);
        loop(room_loops_[i], file.c_str(), wanted.volume, wanted.pitch);
    }

    const auto play = [&](Voice& voice, std::string& playing, const StationPlay::Film& wanted, bool loops) {
        if (wanted.file != playing) {
            voice.stop();
            playing = wanted.file;
            if (!playing.empty()) voice.play(load_sound(sfx_ + playing), loops);
        }
        voice.set_volume(wanted.volume), voice.set_pitch(wanted.pitch);
    };
    // A HoloSuite's film goes on to its end or is cut off with the show.
    play(film_, film_file_, station.film(), false);
    play(tossing_, tossing_file_, station.tossing(), true);
    play(whirring_, whirring_file_, station.whirring(), true);

    for (auto& [file, voice] : ambient_)
        if (!voice.playing()) plan_.ended(file);
    const std::vector<Soundscape::Layer>& layers = plan_.ambience(time, view);
    for (const Soundscape::Layer& layer : layers) {
        const auto [at, fresh] = ambient_.try_emplace(layer.file);
        if (fresh) {
            // Read once: what is heard on the bio deck comes and goes as the camera moves.
            auto [read, unread] = read_.try_emplace(layer.file);
            if (unread) read->second = load_sound(sfx_ + layer.file);
            at->second.set_level(level_);
            at->second.play(read->second, layer.loop);
        }
        at->second.set_volume(layer.volume);
    }
    for (auto at = ambient_.begin(); at != ambient_.end();) {
        const bool wanted = std::any_of(layers.begin(), layers.end(),
                                        [&](const Soundscape::Layer& layer) { return layer.file == at->first; });
        at = wanted ? std::next(at) : ambient_.erase(at);
    }
}

void StationSound::set_level(float sfx) {
    level_ = sfx;
    for (Voice* voice : {&quake_, &meteor_, &temple_, &stones_, &shutters_, &film_, &tossing_, &whirring_})
        voice->set_level(sfx);
    for (Voice& loop : room_loops_) loop.set_level(sfx);
    for (auto& [file, voice] : ambient_) voice.set_level(sfx);
}

void StationSound::leave() {
    const bool reading = reading_.valid();
    plan_.leave(reading || music_.playing(), reading ? next_.from : music_.played());
    reading_ = {};
    ambient_.clear();
    quake_.stop(), meteor_.stop(), temple_.stop(), stones_.stop(), shutters_.stop(), film_.stop(), tossing_.stop(),
        whirring_.stop();
    film_file_.clear(), tossing_file_.clear(), whirring_file_.clear();
    for (Voice& loop : room_loops_) loop.stop();
}

}  // namespace startopia
