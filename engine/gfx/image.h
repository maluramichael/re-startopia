#pragma once
#include <cstdint>
#include <vector>

namespace startopia {

// 32-bit pixels, 0xAARRGGBB, rows top down.
struct Image {
    int w = 0;
    int h = 0;
    std::vector<uint32_t> px;
    std::vector<Image> smaller;  // mip levels, each half the size of the one before; empty if there are none
    bool translucent = false;    // made to be laid over what is behind it, the alpha saying how much stays

    Image() = default;
    Image(int width, int height) : w(width), h(height), px(static_cast<size_t>(width) * height) {}
    uint32_t at(int x, int y) const { return px[static_cast<size_t>(y) * w + x]; }
    uint32_t& at(int x, int y) { return px[static_cast<size_t>(y) * w + x]; }
};

// A row of src pixels stretched to dst: which of them each pixel takes, sampled at its centre. Kept in a table, a
// 64 bit division per pixel is a function call in 32 bit.
inline std::vector<int> nearest_map(int src, int dst) {
    std::vector<int> map(static_cast<size_t>(dst));
    for (int i = 0; i < dst; ++i) map[i] = static_cast<int>((2LL * i + 1) * src / (2LL * dst));
    return map;
}

}  // namespace startopia
