// The game's compressed sounds (.tfa): 16-bit PCM, predicted from the last two samples and stored as small
// deltas. Layout and codes are described in docs/engine/formats.md.
#pragma once
#include "core/bytes.h"

namespace startopia {

struct Audio {
    int channels = 0, rate = 0;
    std::vector<int16_t> samples;  // interleaved
    size_t unread = 0;             // bytes of the file after the last sample (the end marker)
};

// Throws on a header that is not 16-bit PCM and on a stream that ends before the announced sample count.
Audio decode_tfa(const Bytes& data);

// What a loop of this sound that has played for `from` seconds goes on with, fading to silence within `seconds`.
Audio faded(const Audio& loop, double from, double seconds);

}  // namespace startopia
