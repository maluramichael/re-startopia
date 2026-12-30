// The game's films (.bik): Bink video, revision i, with Bink audio of the RDFT kind. Layout and coding are described
// in docs/engine/formats.md.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "core/bytes.h"
#include "formats/tfa.h"
#include "gfx/image.h"

namespace startopia {

class BinkFilm {
public:
    // One colour plane, rows top down. Its size is rounded up to whole blocks of 8x8.
    struct Plane {
        int stride = 0, rows = 0;
        std::vector<uint8_t> px;
    };

    // Reads the head and the list of pictures. Throws on anything that is not a film of the game's kind.
    explicit BinkFilm(Bytes file);

    int width() const { return width_; }
    int height() const { return height_; }
    int pictures() const { return static_cast<int>(offsets_.size()) - 1; }
    double rate() const { return rate_; }  // pictures a second

    // The whole sound, 16 bit. No samples if the film is silent.
    Audio sound() const;

    // Decodes the next picture. false after the last. Throws on a damaged one.
    bool next();
    // Pictures decoded so far.
    int decoded() const { return decoded_; }
    // The picture decoded last: brightness, blue and red difference (these two at half the size), and as colours.
    const std::array<Plane, 3>& planes() const { return now_; }
    void draw(Image& out) const;

private:
    struct Part {
        const uint8_t* data;
        size_t size;
    };
    // Sound and video of a picture. A film without sound has an empty sound part.
    struct Parts {
        Part sound, video;
    };
    Parts parts(int picture) const;

    Bytes file_;
    int width_ = 0, height_ = 0, channels_ = 0, sound_rate_ = 0, decoded_ = 0;
    double rate_ = 0;
    std::vector<uint32_t> offsets_;  // of each picture in the file, then the end
    std::array<Plane, 3> now_, before_;
};

}  // namespace startopia
