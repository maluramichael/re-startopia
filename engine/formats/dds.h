// Textures: the game's .ddt files are DirectDraw Surface files (DXT1, DXT3 or uncompressed 32 bit).
#pragma once
#include "core/bytes.h"
#include "gfx/image.h"

namespace startopia {

// Decodes the picture and its mip levels. Throws on anything else than the three formats and when the file size does
// not match the header including all mip levels.
Image decode_dds(const Bytes& data);

}  // namespace startopia
