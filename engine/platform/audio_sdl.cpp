// Sound on macOS: one SDL output, the voices are added up in its callback.
#include <algorithm>
#include <mutex>
#include <utility>
#include <vector>

#include <re/sdl/audio_output.h>

#include "platform/audio.h"
#include "platform/mixer.h"

namespace startopia {
namespace {

constexpr uint32_t kRate = 44100;

}  // namespace

namespace {

// The output and what plays on it. It opens with the first sound and closes with the program.
struct Output {
    std::mutex mutex;
    Mixer mixer;
    re::sdl::AudioOutput output{kRate,
                                [this](int16_t* out, size_t frames) {
                                    const std::lock_guard<std::mutex> lock(mutex);
                                    mixer.render(out, frames, kRate);
                                },
                                "STARTOPIA_BACKGROUND"};
};

Output& device() {
    static Output one;
    return one;
}

}  // namespace

void Voice::play(Audio audio, bool loop) {
    stop();
    if (audio.samples.empty() || audio.channels < 1 || audio.rate < 1) return;
    track_ = std::make_shared<Track>(Track{std::move(audio), loop});
    if (const std::unique_ptr<Mixer>& recording = recording_mixer()) {
        recording->tracks.push_back(track_);
        return;
    }
    Output& out = device();
    const std::lock_guard<std::mutex> lock(out.mutex);
    out.mixer.tracks.push_back(track_);
}

double Voice::played() const {
    if (!track_) return 0;
    if (recording_mixer()) return track_->at / track_->audio.rate;
    const std::lock_guard<std::mutex> lock(device().mutex);
    return track_->at / track_->audio.rate;
}

void Voice::stop() {
    if (!track_) return;
    if (const std::unique_ptr<Mixer>& recording = recording_mixer()) {
        recording->remove(track_);
    } else {
        Output& out = device();
        const std::lock_guard<std::mutex> lock(out.mutex);
        out.mixer.remove(track_);
    }
    track_ = nullptr;
}

}  // namespace startopia
