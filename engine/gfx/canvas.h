// 2D drawing in software, as far as the menus need it: alpha blended sprites and the game's bitmap fonts.
#pragma once
#include <array>
#include <string>

#include "gfx/image.h"

namespace startopia {

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

// over laid on under, faded by opacity (0..255): colours premultiplied by alpha, the result's alpha says how much of
// under and over together covers.
uint32_t over(uint32_t under, uint32_t over, uint32_t opacity = 255);

// Draws the part src of the atlas (colours premultiplied by alpha) at (x, y), faded by opacity (0..255). Clips both.
void draw_sprite(Image& target, const Image& atlas, const Rect& src, int x, int y, int opacity = 255);

// A font image of the game: white glyphs with a black shadow from '!' on, in rows of cell_height, shapes in alpha.
class Font {
public:
    Font() = default;
    Font(Image image, int cell_height);

    int height() const { return height_; }
    int glyphs() const { return count_; }
    // Where its glyph lies in the font's image, nullptr: it has none.
    const Rect* glyph(unsigned char c) const;
    // Width in pixels; a space and characters without a glyph count half a cell height.
    int width(const std::string& text) const;
    // The text as a picture one cell high, colours as in the font's image (weighted with its alpha), for drawing it
    // smoothed at another size.
    Image strip(const std::string& text) const;
    // Top left of the cell at (x, y). rgb 0xRRGGBB; the text is Windows-1252 as in the game's files.
    void draw(Image& target, const std::string& text, int x, int y, uint32_t rgb) const;

private:
    Image image_;
    std::array<Rect, 256> glyphs_{};
    int height_ = 0, count_ = 0;
};

}  // namespace startopia
