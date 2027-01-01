// Sound output: one device, and the voices are added up in software (platform/mixer.h). Windows: waveOut; macOS: SDL.
#pragma once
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

    // Replaces whatever this voice plays, from `from` seconds on. Without a usable sound device nothing is heard and
    // nothing fails.
    void play(Audio audio, bool loop, double from = 0);
    void stop();
    void set_volume(float volume);  // 1 is the sound as it is, and every new sound starts with it
    void set_level(float level);    // the player's setting: a factor on the volume that new sounds keep
    void set_pitch(float pitch);    // 1 likewise, 2 twice as fast
    // From now on silent. It still plays, so that whoever waits for it or asks how far it is sees no difference.
    void mute() { muted_ = true, set_volume(volume_); }
    // Not yet at its end; a loop has none.
    bool playing() const;
    // Seconds of the present sound that the output has taken, also in background mode, where nothing is heard.
    double played() const;

private:
    std::shared_ptr<Track> track_;  // in the mixer
    float volume_ = 1, level_ = 1;
    bool muted_ = false;
};

}  // namespace startopia
