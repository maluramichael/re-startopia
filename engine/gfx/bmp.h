#pragma once
#include <string>

#include "gfx/image.h"

namespace startopia {

// 32-bit BMP (for -shot). false when the file could not be written.
bool write_bmp(const std::string& path, const Image& image);

}  // namespace startopia
