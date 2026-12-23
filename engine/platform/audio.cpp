#include "platform/audio.h"

#include <algorithm>
#include <utility>

#include <re/background.h>

#include "platform/mixer.h"

namespace startopia {

void Voice::play(Audio audio, bool loop) {
    stop();
    if (const std::unique_ptr<Mixer>& recording = recording_mixer()) {
        if (audio.samples.empty() || audio.channels < 1 || audio.rate < 1) return;
        track_ = std::make_shared<Track>(Track{std::move(audio), loop});
        recording->tracks.push_back(track_);
        return;
    }
    audio_ = std::move(audio);
    if (audio_.samples.empty()) return;
    // A test run is silent, but its sounds take their time.
    if (re::background_mode("STARTOPIA_BACKGROUND"))
        std::fill(audio_.samples.begin(), audio_.samples.end(), int16_t{0});
    WAVEFORMATEX format = {};
    format.wFormatTag = WAVE_FORMAT_PCM;
    format.nChannels = static_cast<WORD>(audio_.channels);
    format.nSamplesPerSec = static_cast<DWORD>(audio_.rate);
    format.wBitsPerSample = 16;
    format.nBlockAlign = static_cast<WORD>(audio_.channels * 2);
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    if (waveOutOpen(&out_, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
        out_ = nullptr;
        return;
    }
    header_ = {};
    header_.lpData = reinterpret_cast<LPSTR>(audio_.samples.data());
    header_.dwBufferLength = static_cast<DWORD>(audio_.samples.size()) * 2;
    if (waveOutPrepareHeader(out_, &header_, sizeof header_) != MMSYSERR_NOERROR) return stop();
    if (loop) {
        header_.dwFlags |= WHDR_BEGINLOOP | WHDR_ENDLOOP;
        header_.dwLoops = 0xFFFFFFFF;
    }
    if (waveOutWrite(out_, &header_, sizeof header_) != MMSYSERR_NOERROR) stop();
}

double Voice::played() const {
    if (track_) return track_->at / track_->audio.rate;
    MMTIME time = {};
    time.wType = TIME_SAMPLES;
    if (!out_ || waveOutGetPosition(out_, &time, sizeof time) != MMSYSERR_NOERROR) return 0;
    // A driver may answer in another unit than asked for.
    if (time.wType == TIME_SAMPLES) return static_cast<double>(time.u.sample) / audio_.rate;
    if (time.wType == TIME_BYTES) return static_cast<double>(time.u.cb) / (audio_.rate * audio_.channels * 2.0);
    return 0;
}

void Voice::stop() {
    if (track_) recording_mixer()->remove(track_);
    track_ = nullptr;
    if (!out_) return;
    waveOutReset(out_);
    if (header_.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(out_, &header_, sizeof header_);
    waveOutClose(out_);
    out_ = nullptr;
    header_ = {};
}

}  // namespace startopia
