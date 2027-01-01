#include "platform/audio.h"

#include <algorithm>
#include <functional>
#include <mutex>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>

#include <array>
#include <atomic>
#include <thread>

#include <re/background.h>
#else
#include <re/sdl/audio_output.h>
#endif

#include "platform/mixer.h"

namespace startopia {
namespace {

constexpr uint32_t kRate = 44100;

#ifdef _WIN32
// A thread of its own hands the device one short buffer after another, filled by fill. waveOutSetVolume will not do in
// place of the mixer: it sets the volume of the whole program.
class WaveOutput {
public:
    explicit WaveOutput(std::function<void(int16_t*, size_t)> fill) : fill_(std::move(fill)) {
        event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        const WAVEFORMATEX format = {WAVE_FORMAT_PCM, 2, kRate, kRate * 4, 4, 16, 0};
        if (!event_ || waveOutOpen(&out_, WAVE_MAPPER, &format, reinterpret_cast<DWORD_PTR>(event_), 0,
                                   CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            out_ = nullptr;
            return;
        }
        for (Buffer& buffer : buffers_) {
            buffer.header.lpData = reinterpret_cast<LPSTR>(buffer.samples.data());
            buffer.header.dwBufferLength = static_cast<DWORD>(sizeof buffer.samples);
            if (waveOutPrepareHeader(out_, &buffer.header, sizeof buffer.header) == MMSYSERR_NOERROR) send(buffer);
        }
        thread_ = std::thread([this] {
            while (!done_) {
                WaitForSingleObject(event_, 100);
                for (Buffer& buffer : buffers_)
                    if (!done_ && (buffer.header.dwFlags & WHDR_DONE)) send(buffer);
            }
        });
    }
    ~WaveOutput() {
        done_ = true;
        if (thread_.joinable()) {
            SetEvent(event_);
            thread_.join();
        }
        if (out_) {
            waveOutReset(out_);
            for (Buffer& buffer : buffers_)
                if (buffer.header.dwFlags & WHDR_PREPARED)
                    waveOutUnprepareHeader(out_, &buffer.header, sizeof buffer.header);
            waveOutClose(out_);
        }
        if (event_) CloseHandle(event_);
    }
    WaveOutput(const WaveOutput&) = delete;
    WaveOutput& operator=(const WaveOutput&) = delete;

private:
    // Four of them make 93 ms.
    static constexpr size_t kFrames = 1024;
    struct Buffer {
        std::array<int16_t, kFrames * 2> samples{};
        WAVEHDR header{};
    };
    void send(Buffer& buffer) {
        fill_(buffer.samples.data(), kFrames);
        // A test run is silent, but its sounds take their time.
        if (silent_) buffer.samples.fill(0);
        waveOutWrite(out_, &buffer.header, sizeof buffer.header);
    }

    std::function<void(int16_t*, size_t)> fill_;
    const bool silent_ = re::background_mode("STARTOPIA_BACKGROUND");
    HANDLE event_ = nullptr;
    HWAVEOUT out_ = nullptr;
    std::array<Buffer, 4> buffers_{};
    std::atomic<bool> done_{false};
    std::thread thread_;  // after what it uses
};
#endif

// The output and what plays on it. It opens with the first sound and closes with the program.
struct Output {
    std::mutex mutex;
    Mixer mixer;
    const std::function<void(int16_t*, size_t)> fill = [this](int16_t* out, size_t frames) {
        const std::lock_guard<std::mutex> lock(mutex);
        mixer.render(out, frames, kRate);
    };
#ifdef _WIN32
    WaveOutput device{fill};
#else
    re::sdl::AudioOutput device{kRate, fill, "STARTOPIA_BACKGROUND"};
#endif
};

Output& output() {
    static Output one;
    return one;
}

// Calls what on the track with the output held still; a recording has no output and no other thread.
template <class What>
auto held(What what) {
    if (recording_mixer()) return what();
    const std::lock_guard<std::mutex> lock(output().mutex);
    return what();
}

}  // namespace

void Voice::play(Audio audio, bool loop, double from) {
    stop();
    if (audio.samples.empty() || audio.channels < 1 || audio.rate < 1) return;
    const double first = std::max(from, 0.0) * audio.rate;
    volume_ = 1;
    track_ = std::make_shared<Track>(Track{std::move(audio), loop, first, muted_ ? 0.0f : level_});
    if (const std::unique_ptr<Mixer>& recording = recording_mixer()) {
        recording->tracks.push_back(track_);
        return;
    }
    held([&] { output().mixer.tracks.push_back(track_); });
}

void Voice::stop() {
    if (!track_) return;
    held([&] { (recording_mixer() ? *recording_mixer() : output().mixer).remove(track_); });
    track_ = nullptr;
}

void Voice::set_volume(float volume) {
    volume_ = volume;
    if (track_) held([&] { track_->volume = muted_ ? 0 : volume_ * level_; });
}

void Voice::set_level(float level) {
    level_ = level;
    set_volume(volume_);
}

void Voice::set_pitch(float pitch) {
    if (track_) held([&] { track_->pitch = pitch; });
}

bool Voice::playing() const {
    return track_ && held([&] { return !track_->over(); });
}

double Voice::played() const {
    return track_ ? held([&] { return track_->at / track_->audio.rate; }) : 0;
}

}  // namespace startopia
