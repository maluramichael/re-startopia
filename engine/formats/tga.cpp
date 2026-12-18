#include "formats/tga.h"

namespace startopia {

Image decode_tga(const Bytes& data) {
    Reader r(data);
    const uint8_t id_length = r.get<uint8_t>();
    const uint8_t map_type = r.get<uint8_t>();
    const uint8_t type = r.get<uint8_t>();
    r.take(9);  // colour map and origin
    const int w = r.get<uint16_t>();
    const int h = r.get<uint16_t>();
    const uint8_t bpp = r.get<uint8_t>();
    const uint8_t descriptor = r.get<uint8_t>();
    if (map_type != 0 || type != 2 || (bpp != 24 && bpp != 32) || (descriptor & 0x10)) r.fail("unsupported TGA kind");
    r.take(id_length);

    const size_t bytes = bpp / 8;
    const uint8_t* src = r.take(static_cast<size_t>(w) * h * bytes);
    Image image(w, h);
    const bool top_down = (descriptor & 0x20) != 0;
    for (int y = 0; y < h; ++y) {
        const int row = top_down ? y : h - 1 - y;
        for (int x = 0; x < w; ++x, src += bytes) {
            const uint32_t a = bytes == 4 ? src[3] : 255;
            image.at(x, row) =
                a << 24 | static_cast<uint32_t>(src[2]) << 16 | static_cast<uint32_t>(src[1]) << 8 | src[0];
        }
    }
    return image;
}

}  // namespace startopia
