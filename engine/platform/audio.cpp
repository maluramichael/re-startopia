#include "platform/audio.h"

#include <utility>

namespace startopia {

void Voice::play(Audio audio, bool loop) {
    stop();
    audio_ = std::move(audio);
    if (audio_.samples.empty()) return;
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
    header_.dwBufferLength = static_cast<DWORD>(audio_.samples.size() * 2);
    if (waveOutPrepareHeader(out_, &header_, sizeof header_) != MMSYSERR_NOERROR) return stop();
    if (loop) {
        header_.dwFlags |= WHDR_BEGINLOOP | WHDR_ENDLOOP;
        header_.dwLoops = 0xFFFFFFFF;
    }
    if (waveOutWrite(out_, &header_, sizeof header_) != MMSYSERR_NOERROR) stop();
}

void Voice::stop() {
    if (!out_) return;
    waveOutReset(out_);
    if (header_.dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(out_, &header_, sizeof header_);
    waveOutClose(out_);
    out_ = nullptr;
    header_ = {};
}

}  // namespace startopia
