#include "gfx/bmp.h"

#include <array>
#include <cstdint>
#include <cstdio>

namespace startopia {

bool write_bmp(const std::string& path, const Image& image) {
    constexpr uint32_t kHeader = 54;  // file header 14, picture header 40
    const uint32_t bytes = static_cast<uint32_t>(image.px.size()) * 4;
    std::array<uint8_t, kHeader> header = {};
    const auto put = [&](size_t at, uint32_t value, int size) {
        for (int i = 0; i < size; ++i) header[at + i] = static_cast<uint8_t>(value >> (8 * i));
    };
    put(0, 0x4D42, 2);  // "BM"
    put(2, kHeader + bytes, 4);
    put(10, kHeader, 4);
    put(14, 40, 4);
    put(18, static_cast<uint32_t>(image.w), 4);
    put(22, static_cast<uint32_t>(-image.h), 4);  // top down
    put(26, 1, 2);                                // planes
    put(28, 32, 2);                               // bits per pixel
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(header.data(), 1, header.size(), f) == header.size() &&
                    std::fwrite(image.px.data(), 1, bytes, f) == bytes;
    return std::fclose(f) == 0 && ok;
}

}  // namespace startopia
