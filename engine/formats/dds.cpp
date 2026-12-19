#include "formats/dds.h"

#include <algorithm>

namespace startopia {
namespace {

constexpr uint32_t fourcc(const char (&s)[5]) {
    return static_cast<uint32_t>(s[0]) | static_cast<uint32_t>(s[1]) << 8 | static_cast<uint32_t>(s[2]) << 16 |
           static_cast<uint32_t>(s[3]) << 24;
}

uint32_t expand565(uint32_t c) {
    const uint32_t r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    return ((r << 3 | r >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (b << 3 | b >> 2);
}

// (a * wa + b * wb) / (wa + wb) per colour channel.
uint32_t mix(uint32_t a, uint32_t b, uint32_t wa, uint32_t wb) {
    uint32_t out = 0;
    for (int shift = 0; shift < 24; shift += 8)
        out |= ((((a >> shift) & 255) * wa + ((b >> shift) & 255) * wb) / (wa + wb)) << shift;
    return out;
}

// One 8-byte colour block into 16 pixels. DXT1 (not DXT3) has a second mode with a transparent index.
void colour_block(const uint8_t* src, bool dxt1, uint32_t (&out)[16]) {
    uint16_t c0, c1;
    uint32_t bits;
    std::memcpy(&c0, src, 2);
    std::memcpy(&c1, src + 2, 2);
    std::memcpy(&bits, src + 4, 4);
    uint32_t palette[4] = {expand565(c0) | 0xFF000000u, expand565(c1) | 0xFF000000u, 0, 0};
    if (!dxt1 || c0 > c1) {
        palette[2] = mix(palette[0], palette[1], 2, 1) | 0xFF000000u;
        palette[3] = mix(palette[0], palette[1], 1, 2) | 0xFF000000u;
    } else {
        palette[2] = mix(palette[0], palette[1], 1, 1) | 0xFF000000u;
        palette[3] = 0;
    }
    for (int i = 0; i < 16; ++i) out[i] = palette[(bits >> (2 * i)) & 3];
}

}  // namespace

Image decode_dds(const Bytes& data) {
    Reader r(data);
    if (r.get<uint32_t>() != fourcc("DDS ")) r.fail("not a DDS file");
    uint32_t header[31];
    std::memcpy(header, r.take(sizeof(header)), sizeof(header));
    const uint32_t height = header[2], width = header[3], mips = std::max(header[6], 1u);
    const uint32_t pf_flags = header[19], code = header[20], bits = header[21];
    if (header[0] != 124 || header[18] != 32) r.fail("unknown DDS header");
    if (width == 0 || height == 0 || width > 4096 || height > 4096 || mips > 13) r.fail("implausible DDS size");
    const bool dxt1 = (pf_flags & 4) && code == fourcc("DXT1");
    const bool dxt3 = (pf_flags & 4) && code == fourcc("DXT3");
    const bool argb =
        !(pf_flags & 4) && bits == 32 && header[22] == 0xFF0000 && header[23] == 0xFF00 && header[24] == 0xFF;
    if (!dxt1 && !dxt3 && !argb) r.fail("unsupported DDS pixel format");

    size_t total = 0;
    for (uint32_t level = 0; level < mips; ++level) {
        const size_t w = std::max(width >> level, 1u), h = std::max(height >> level, 1u);
        total += argb ? w * h * 4 : ((w + 3) / 4) * ((h + 3) / 4) * (dxt1 ? 8 : 16);
    }
    if (total != data.size() - r.pos()) r.fail("DDS size does not match the header");

    const auto decode = [&](uint32_t level) {
        Image image(static_cast<int>(std::max(width >> level, 1u)), static_cast<int>(std::max(height >> level, 1u)));
        if (argb) {
            std::memcpy(image.px.data(), r.take(image.px.size() * 4), image.px.size() * 4);
            return image;
        }
        for (int by = 0; by < image.h; by += 4) {
            for (int bx = 0; bx < image.w; bx += 4) {
                const uint8_t* alpha = dxt3 ? r.take(8) : nullptr;
                uint32_t block[16];
                colour_block(r.take(8), dxt1, block);
                for (int y = 0; y < 4 && by + y < image.h; ++y) {
                    for (int x = 0; x < 4 && bx + x < image.w; ++x) {
                        const int i = y * 4 + x;
                        uint32_t c = block[i];
                        if (alpha) {
                            const uint32_t a = (alpha[i / 2] >> (i % 2 * 4)) & 15;
                            c = (c & 0x00FFFFFFu) | (a * 17) << 24;
                        }
                        image.at(bx + x, by + y) = c;
                    }
                }
            }
        }
        return image;
    };
    Image image = decode(0);
    // The original blends every DXT3 picture and none of the others (read from its draw calls).
    image.translucent = dxt3;
    for (uint32_t level = 1; level < mips; ++level) image.smaller.push_back(decode(level));
    return image;
}

}  // namespace startopia
