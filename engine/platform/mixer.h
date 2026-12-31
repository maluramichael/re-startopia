// The sounds that play, added up in software: for the output device (platform/audio), and for the recording of a run,
// which has none.
#pragma once
#include <algorithm>
#include <cstdint>
#include <memory>
#include <vector>

#include "formats/tfa.h"

namespace startopia {

struct Track {
    Audio audio;
    bool loop = false;
    double at = 0;  // frames played
    float volume = 1;
    float pitch = 1;  // 2: twice as fast

    bool over() const {
        const size_t frames = audio.samples.size() / static_cast<size_t>(audio.channels);
        return !loop && at >= static_cast<double>(frames);
    }

    // Adds itself to stereo sums at this rate. false at its end.
    bool add(std::vector<int>& sums, uint32_t rate) {
        const size_t channels = static_cast<size_t>(audio.channels), frames = audio.samples.size() / channels;
        const double step = static_cast<double>(audio.rate) * pitch / rate;
        for (size_t i = 0; i + 1 < sums.size(); i += 2, at += step) {
            if (at >= static_cast<double>(frames)) {
                if (!loop) return false;
                at -= static_cast<double>(frames);
            }
            const size_t now = static_cast<size_t>(at);
            const size_t next = now + 1 < frames ? now + 1 : loop ? 0 : now;
            const double part = at - static_cast<double>(now);
            for (size_t side = 0; side < 2; ++side) {
                const size_t c = std::min(side, channels - 1);
                const double a = audio.samples[now * channels + c], b = audio.samples[next * channels + c];
                sums[i + side] += static_cast<int>((a + (b - a) * part) * volume);
            }
        }
        return true;
    }
};

struct Mixer {
    std::vector<std::shared_ptr<Track>> tracks;
    std::vector<int> sums;

    // The next pairs of all tracks, every sum divided by quieter.
    void render(int16_t* out, size_t pairs, uint32_t rate, int quieter = 1) {
        sums.assign(pairs * 2, 0);
        tracks.erase(std::remove_if(tracks.begin(), tracks.end(),
                                    [&](const std::shared_ptr<Track>& t) { return !t->add(sums, rate); }),
                     tracks.end());
        for (size_t i = 0; i < sums.size(); ++i)
            out[i] = static_cast<int16_t>(std::max(-32768, std::min(32767, sums[i] / quieter)));
    }
    void remove(const std::shared_ptr<Track>& track) {
        tracks.erase(std::remove(tracks.begin(), tracks.end(), track), tracks.end());
    }
};

// Set for a recording before the first sound: the voices play into it, and nothing goes to a device.
inline std::unique_ptr<Mixer>& recording_mixer() {
    static std::unique_ptr<Mixer> mixer;
    return mixer;
}

}  // namespace startopia
