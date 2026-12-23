// Sound output. Windows: waveOut, every voice has its own device and Windows mixes them (audio.cpp). macOS: SDL, one
// device and a small mixer (audio_sdl.cpp).
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

#include <memory>

#include "formats/tfa.h"

namespace startopia {

struct Track;  // platform/mixer.h

class Voice {
public:
    Voice() = default;
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;
    ~Voice() { stop(); }

    // Replaces whatever this voice plays. Without a usable sound device nothing is heard and nothing fails.
    void play(Audio audio, bool loop);
    void stop();
    // Seconds of the present sound that the output has taken, also in background mode, where nothing is heard.
    double played() const;

private:
    std::shared_ptr<Track> track_;  // in a software mixer
#ifdef _WIN32
    Audio audio_;
    HWAVEOUT out_ = nullptr;
    WAVEHDR header_ = {};
#endif
};

}  // namespace startopia
