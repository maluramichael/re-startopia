// What -showcase and -showcase-record add to a run of the autopilot: the caption in the top right corner, the speed
// keys and the video.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include <re/video_recorder.h>

#include "gfx/canvas.h"
#include "gfx/frame.h"

namespace startopia {

// The next of 1x 2x 4x ... 128x and as fast as it can (0), up or down.
int next_speed(int speed, bool faster);

// A line in the top right corner, sized with the height of the window.
class Caption {
public:
    explicit Caption(const std::string& game_dir);
    // Empty: no caption.
    void set(const std::string& text);
    void draw(Frame& frame, int width, int height) const;

private:
    Font font_;
    std::string text_;
    Image box_;
};

// 1920x1080 at the autopilot's 24 pictures a second; the sound is mixed without a device (platform/mixer.h).
class Recording {
public:
    static constexpr int kWidth = 1920, kHeight = 1080;

    // speed: only every so many pictures of the autopilot go into the video. Throws if ffmpeg does not start.
    Recording(const std::string& file, int speed);
    // One picture of the autopilot: whether it belongs into the video.
    bool due() { return pacer_.step(); }
    // The picture and the sound that goes with it. Throws if it cannot be written.
    void add(const Image& picture);
    // Writes the file. Throws if that fails.
    void finish();
    double seconds() const;                          // of the video so far
    void slow_down() { pacer_ = re::VideoPacer(); }  // the end of a run is seen at 1x

private:
    re::VideoRecorder recorder_;
    re::VideoPacer pacer_;
    std::vector<int16_t> sound_;
};

}  // namespace startopia
