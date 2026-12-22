// Sound on macOS: one SDL output, the voices are added up in its callback.
#include <algorithm>
#include <mutex>
#include <utility>
#include <vector>

#include <re/sdl/audio_output.h>

#include "platform/audio.h"

namespace startopia {
namespace {

constexpr uint32_t kRate = 44100;

}  // namespace

struct Voice::Track {
    Audio audio;
    bool loop = false;
    double at = 0;  // frames played

    // Adds itself to stereo sums. false at its end.
    bool add(std::vector<int>& sums) {
        const size_t channels = static_cast<size_t>(audio.channels), frames = audio.samples.size() / channels;
        const double step = static_cast<double>(audio.rate) / kRate;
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
                sums[i + side] += static_cast<int>(a + (b - a) * part);
            }
        }
        return true;
    }

    // The output and what plays on it. It opens with the first sound and closes with the program.
    struct Mixer {
        std::mutex mutex;
        std::vector<std::shared_ptr<Track>> tracks;
        std::vector<int> sums;
        re::sdl::AudioOutput output{kRate, [this](int16_t* out, size_t frames) { render(out, frames); },
                                    "STARTOPIA_BACKGROUND"};

        void render(int16_t* out, size_t frames) {
            const std::lock_guard<std::mutex> lock(mutex);
            sums.assign(frames * 2, 0);
            tracks.erase(std::remove_if(tracks.begin(), tracks.end(),
                                        [this](const std::shared_ptr<Track>& t) { return !t->add(sums); }),
                         tracks.end());
            for (size_t i = 0; i < sums.size(); ++i)
                out[i] = static_cast<int16_t>(std::max(-32768, std::min(32767, sums[i])));
        }
    };
    static Mixer& mixer() {
        static Mixer one;
        return one;
    }
};

void Voice::play(Audio audio, bool loop) {
    stop();
    if (audio.samples.empty() || audio.channels < 1 || audio.rate < 1) return;
    track_ = std::make_shared<Track>();
    track_->audio = std::move(audio);
    track_->loop = loop;
    Track::Mixer& mixer = Track::mixer();
    const std::lock_guard<std::mutex> lock(mixer.mutex);
    mixer.tracks.push_back(track_);
}

double Voice::played() const {
    if (!track_) return 0;
    const std::lock_guard<std::mutex> lock(Track::mixer().mutex);
    return track_->at / track_->audio.rate;
}

void Voice::stop() {
    if (!track_) return;
    Track::Mixer& mixer = Track::mixer();
    const std::lock_guard<std::mutex> lock(mixer.mutex);
    mixer.tracks.erase(std::remove(mixer.tracks.begin(), mixer.tracks.end(), track_), mixer.tracks.end());
    track_ = nullptr;
}

}  // namespace startopia
