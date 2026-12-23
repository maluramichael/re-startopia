#include "showcase.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "formats/tga.h"
#include "platform/files.h"
#include "platform/mixer.h"

namespace startopia {
namespace {

constexpr int kFontCell = 12, kRate = 48000, kFps = 24;

}  // namespace

int next_speed(int speed, bool faster) {
    if (faster) return speed == 0 || speed >= 128 ? 0 : speed * 2;
    if (speed == 0) return 128;
    int below = 1;
    while (below * 2 < speed) below *= 2;
    return below;
}

Caption::Caption(const std::string& game_dir)
    : font_(decode_tga(read_file(game_dir + "/data/JohnTestFont1.tga")), kFontCell) {}

void Caption::set(const std::string& text) {
    if (text == text_) return;
    text_ = text;
    if (text.empty()) return;
    const Image strip = font_.strip(text);
    box_ = Image(strip.w + 8, strip.h + 4);
    std::fill(box_.px.begin(), box_.px.end(), 0xB0000000u);
    draw_sprite(box_, strip, {0, 0, strip.w, strip.h}, 4, 2);
}

void Caption::draw(Frame& frame, int width, int height) const {
    if (text_.empty()) return;
    const double zoom = std::max(1.0, height / 480.0);
    const int w = static_cast<int>(std::lround(box_.w * zoom)), h = static_cast<int>(std::lround(box_.h * zoom)),
              margin = static_cast<int>(std::lround(6 * zoom));
    frame.layers.push_back({&box_, {width - w - margin, margin, w, h}});
}

Recording::Recording(const std::string& file, int speed) : pacer_(speed) {
    // Before the first sound.
    recording_mixer() = std::make_unique<Mixer>();
    re::VideoFormat format;
    format.width = kWidth, format.height = kHeight, format.fps = kFps, format.audio_rate = kRate;
    if (!recorder_.open(file, format)) throw std::runtime_error(recorder_.error());
}

void Recording::add(const Image& picture) {
    sound_.resize(recorder_.samples_due() * 2);
    // Half volume: at full volume speech over effects overdrives.
    recording_mixer()->render(sound_.data(), recorder_.samples_due(), kRate, 2);
    if (!recorder_.frame(picture.px.data(), picture.px.size() * sizeof(uint32_t), sound_.data()))
        throw std::runtime_error(recorder_.error());
}

void Recording::finish() {
    if (!recorder_.finish()) throw std::runtime_error(recorder_.error());
}

double Recording::seconds() const {
    return static_cast<double>(recorder_.frames()) / kFps;
}

}  // namespace startopia
