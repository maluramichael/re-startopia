// Uncompressed true colour TGA (type 2), 24 or 32 bit: the game's fonts, overlays and cursors.
#pragma once
#include "core/bytes.h"
#include "gfx/image.h"

namespace startopia {

// Rows come out top down; 24-bit pixels get full alpha. Throws on every other TGA kind and on a short file.
Image decode_tga(const Bytes& data);

}  // namespace startopia
