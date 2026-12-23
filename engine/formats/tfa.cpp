#include "formats/tfa.h"

#include <algorithm>

namespace startopia {
namespace {

constexpr int kEscape = 15;

// Code 0..14 picks one of these steps; the stream chooses the row and can scale it (256 is one).
constexpr int16_t kSteps[5][15] = {
    {0, 1, 2, 3, 4, 5, 6, 7, -7, -6, -5, -4, -3, -2, -1},
    {0, 1, 2, 4, 8, 16, 32, 64, -64, -32, -16, -8, -4, -2, -1},
    {0, 64, 128, 192, 256, 320, 384, 448, -448, -384, -320, -256, -192, -128, -64},
    {0, 1, 2, 3, 5, 8, 13, 21, -1, -2, -3, -5, -8, -13, -21},
    {0, 1, 2, 7, 8, 9, 10, 11, -1, -2, -7, -8, -9, -10, -11},
};

// Fields of 4, 8 and 16 bits, low half of each byte first.
class Nibbles {
public:
    Nibbles(const uint8_t* data, size_t size) : data_(data), size_(size) {}

    uint32_t get(int bits) {
        uint32_t v = 0;
        for (int shift = 0; shift < bits; shift += 4, ++pos_) {
            if (pos_ >= size_ * 2) throw std::runtime_error("sound stream ends early");
            v |= static_cast<uint32_t>(data_[pos_ / 2] >> (pos_ % 2 * 4) & 15) << shift;
        }
        return v;
    }

    size_t bytes_left() const { return size_ - (pos_ + 1) / 2; }

private:
    const uint8_t* data_;
    size_t size_, pos_ = 0;
};

}  // namespace

Audio decode_tfa(const Bytes& data) {
    Reader r(data);
    Audio audio;
    if (r.get<uint16_t>() != 1) r.fail("not a PCM sound");
    audio.channels = r.get<uint16_t>();
    audio.rate = static_cast<int>(r.get<uint32_t>());
    r.take(6);  // bytes per second and per frame
    if (r.get<uint16_t>() != 16 || r.get<uint16_t>() != 0) r.fail("not a 16-bit sound");
    if (audio.channels < 1 || audio.channels > 2 || audio.rate < 1) r.fail("impossible sound format");
    const uint32_t count = r.get<uint32_t>();
    const size_t size = data.size() - r.pos();
    // A zero run is the densest code: 256 samples in 2 bytes.
    if (count / 128 > size) r.fail("sample count larger than the stream");
    Nibbles in(r.take(size), size);
    audio.samples.reserve(count);

    // history[at] holds the prediction for the next sample: the line through the two samples before it.
    int16_t history[4] = {};
    int at = 0, row = 0, shift = 0, zeros = 0, literals = 0;
    uint32_t scale = 256;
    const auto step = [&](uint32_t code) {
        if (code == kEscape) throw std::runtime_error("sound stream has no step 15");
        return static_cast<int32_t>(static_cast<uint32_t>(kSteps[row][code]) * scale) >> 8;
    };
    const auto pick_row = [&] {
        row = static_cast<int>(in.get(4));
        if (row > 4) throw std::runtime_error("sound stream picks a missing step row");
    };

    while (audio.samples.size() < count) {
        int sample = history[at];
        if (zeros > 0) {
            --zeros;
            sample = 0;
        } else if (literals > 0) {
            --literals;
            sample = static_cast<int16_t>(in.get(16));
        } else {
            const uint32_t code = in.get(4);
            if (code != kEscape) {
                sample += step(code);
            } else {
                switch (in.get(4)) {
                    case 1:  // new shift for the byte deltas, then one of them
                        shift = static_cast<int>(in.get(4));
                        sample += static_cast<int8_t>(in.get(8)) * (1 << shift);
                        break;
                    case 0:
                        sample += static_cast<int8_t>(in.get(8)) * (1 << shift);
                        break;
                    case 2:
                        sample = static_cast<int16_t>(in.get(16));
                        break;
                    case 3:
                        pick_row();
                        sample += step(in.get(4));
                        break;
                    case 4:  // a run of silence, this sample included
                        zeros = static_cast<int>(in.get(8));
                        sample = 0;
                        break;
                    case 5:  // a run of plain samples, this one included
                        literals = static_cast<int>(in.get(8));
                        sample = static_cast<int16_t>(in.get(16));
                        break;
                    case 6: {
                        pick_row();
                        const uint32_t exponent = in.get(4);
                        scale = (in.get(4) | 16) << (exponent + 4);
                        sample += step(in.get(4));
                        break;
                    }
                    case 15:  // byte 0: a marker with a version or the end follows; else just the prediction
                        if (in.get(8) != 0) break;
                        if (in.get(16) > 1) throw std::runtime_error("sound stream ends before its sample count");
                        continue;
                    default:
                        break;
                }
            }
        }
        const int16_t value = static_cast<int16_t>(sample);
        audio.samples.push_back(value);
        history[at] = value;
        at = (at + 1) & 3;
        history[at] = static_cast<int16_t>(2 * history[(at + 3) & 3] - history[(at + 2) & 3]);
    }
    audio.unread = in.bytes_left();
    return audio;
}

Audio faded(const Audio& loop, double from, double seconds) {
    Audio out;
    out.channels = loop.channels, out.rate = loop.rate;
    const size_t channels = static_cast<size_t>(std::max(loop.channels, 1)), frames = loop.samples.size() / channels;
    const size_t length = static_cast<size_t>(std::max(seconds, 0.0) * loop.rate);
    if (!frames) return out;
    const size_t first = static_cast<size_t>(std::max(from, 0.0) * loop.rate);
    out.samples.reserve(length * channels);
    for (size_t i = 0; i < length; ++i)
        for (size_t c = 0; c < channels; ++c)
            out.samples.push_back(static_cast<int16_t>(loop.samples[(first + i) % frames * channels + c] *
                                                       static_cast<double>(length - i) / static_cast<double>(length)));
    return out;
}

}  // namespace startopia
