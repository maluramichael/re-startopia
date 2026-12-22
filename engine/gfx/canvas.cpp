#include "gfx/canvas.h"

#include <algorithm>

namespace startopia {
namespace {

constexpr int kFirstChar = '!';
constexpr uint32_t kInk = 0x20;    // a column is empty when no pixel's alpha is above this
constexpr uint32_t kSolid = 0x80;  // text is drawn without soft edges, as the original does

}  // namespace

// The game's atlases carry their colours already weighted with the alpha: they are added to what shows through.
uint32_t over(uint32_t under, uint32_t over, uint32_t opacity) {
    const uint32_t a = (over >> 24) * opacity / 255;
    uint32_t out = (a + ((under >> 24) * (255 - a) + 127) / 255) << 24;
    for (int shift = 0; shift < 24; shift += 8) {
        const uint32_t d = under >> shift & 255, s = (over >> shift & 255) * opacity / 255;
        out |= std::min(255u, s + (d * (255 - a) + 127) / 255) << shift;
    }
    return out;
}

void draw_sprite(Image& target, const Image& atlas, const Rect& src, int x, int y, int opacity) {
    for (int row = 0; row < src.h; ++row) {
        const int sy = src.y + row, ty = y + row;
        if (sy < 0 || sy >= atlas.h || ty < 0 || ty >= target.h) continue;
        for (int col = 0; col < src.w; ++col) {
            const int sx = src.x + col, tx = x + col;
            if (sx < 0 || sx >= atlas.w || tx < 0 || tx >= target.w) continue;
            const uint32_t pixel = atlas.at(sx, sy);
            if (pixel >> 24) target.at(tx, ty) = over(target.at(tx, ty), pixel, static_cast<uint32_t>(opacity));
        }
    }
}

Font::Font(Image image, int cell_height) : image_(std::move(image)), height_(cell_height) {
    int code = kFirstChar;
    // The original counts rows from the bottom of the flipped image and leaves out a last row that reaches it.
    for (int top = 0; top + cell_height < image_.h && code < 256; top += cell_height) {
        const auto inked = [&](int x) {
            for (int y = top; y < top + cell_height; ++y)
                if (image_.at(x, y) >> 24 > kInk) return true;
            return false;
        };
        int left = -1;
        bool gap_skipped = false;
        for (int x = 0; x <= image_.w && code < 256; ++x) {
            const bool ink = x < image_.w && inked(x);
            if (ink && left < 0) left = x;
            if (ink || left < 0) continue;
            // The two strokes of '"' are one glyph.
            if (code == '"' && !gap_skipped && x < image_.w) {
                gap_skipped = true;
                while (x + 1 < image_.w && !inked(x + 1)) ++x;  // the whole gap: 2 pixels in titlefont1
                continue;
            }
            glyphs_[code++] = {left, top, x - left, cell_height};
            left = -1;
        }
    }
    count_ = code - kFirstChar;
}

const Rect* Font::glyph(unsigned char c) const {
    return glyphs_[c].w ? &glyphs_[c] : nullptr;
}

int Font::width(const std::string& text) const {
    int sum = 0;
    for (const char c : text) {
        const Rect* g = glyph(static_cast<unsigned char>(c));
        sum += g ? g->w : height_ / 2;
    }
    return sum;
}

Image Font::strip(const std::string& text) const {
    Image out(width(text), height_);
    int x = 0;
    for (const char c : text) {
        const Rect* g = glyph(static_cast<unsigned char>(c));
        for (int row = 0; g && row < g->h; ++row)
            for (int col = 0; col < g->w; ++col) out.at(x + col, row) = image_.at(g->x + col, g->y + row);
        x += g ? g->w : height_ / 2;
    }
    return out;
}

void Font::draw(Image& target, const std::string& text, int x, int y, uint32_t rgb) const {
    for (const char c : text) {
        const Rect* g = glyph(static_cast<unsigned char>(c));
        if (!g) {
            x += height_ / 2;
            continue;
        }
        for (int row = 0; row < g->h; ++row) {
            for (int col = 0; col < g->w; ++col) {
                const int tx = x + col, ty = y + row;
                if (tx < 0 || ty < 0 || tx >= target.w || ty >= target.h) continue;
                const uint32_t texel = image_.at(g->x + col, g->y + row);
                // The images hold white letters with a black shadow; only the white takes the colour.
                if (texel >> 24 >= kSolid) target.at(tx, ty) = 0xFF000000u | ((texel & 0x800000) ? rgb : 0);
            }
        }
        x += g->w;
    }
}

}  // namespace startopia
