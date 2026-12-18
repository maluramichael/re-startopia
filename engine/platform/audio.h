// Sound output through waveOut. Every voice has its own device, Windows mixes them.
#pragma once
#include <windows.h>
#include <mmsystem.h>

#include "formats/tfa.h"

namespace startopia {

class Voice {
public:
    Voice() = default;
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;
    ~Voice() { stop(); }

    // Replaces whatever this voice plays. Without a usable sound device nothing is heard and nothing fails.
    void play(Audio audio, bool loop);
    void stop();

private:
    Audio audio_;
    HWAVEOUT out_ = nullptr;
    WAVEHDR header_ = {};
};

}  // namespace startopia
