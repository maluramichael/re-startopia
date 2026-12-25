#include "world/bio_brush.h"

#include "core/bytes.h"
#include "formats/dds.h"

namespace startopia {
namespace {

// Where the parts lie in Interface/32bio.tga (128 x 128) and on the panel, read off the picture; the spacing of 31
// pixels for the four buttons and their 23 x 18 size are the original's OSD_BIO_BUTTON_STEP, _WIDTH and _DEPTH.
constexpr Rect kFrame{2, 71, 124, 55};
constexpr Rect kToolAt{4, 24, 23, 18};  // the first tool on the panel
constexpr int kToolStep = 31;
constexpr Rect kSizeAt{16, 7, 18, 11};  // the first size button on the panel
constexpr int kSizeStep = 19;
constexpr Rect kLit{17, 5, 18, 12};  // the first size button lit, in the picture's top row

}  // namespace

BioBrush::BioBrush(const std::string& game_dir)
    : art_(decode_dds(read_file(game_dir + "/data/Interface/32bio.tga.ddt"))) {}

Rect BioBrush::where(int ui_height) {
    return {0, ui_height - kFrame.h - 24, kFrame.w, kFrame.h};
}

Rect BioBrush::tool_button(int tool, int ui_height) {
    const Rect panel = where(ui_height);
    return {panel.x + kToolAt.x + kToolStep * tool, panel.y + kToolAt.y, kToolAt.w, kToolAt.h};
}

Rect BioBrush::size_button(int size, int ui_height) {
    const Rect panel = where(ui_height);
    return {panel.x + kSizeAt.x + kSizeStep * size, panel.y + kSizeAt.y, kSizeAt.w, kSizeAt.h};
}

bool BioBrush::press(int x, int y, int ui_height) {
    if (!where(ui_height).contains(x, y)) return false;
    for (int i = 0; i < 4; ++i)
        if (tool_button(i, ui_height).contains(x, y)) {
            tool_ = static_cast<Tool>(i);
            drawn_ = false;
        }
    for (int i = 0; i < 5; ++i)
        if (size_button(i, ui_height).contains(x, y)) {
            size_ = i;
            drawn_ = false;
        }
    return true;
}

uint8_t BioBrush::command(bool raise) const {
    // Land::command: bits 0 and 1 what (0 land, 1 water, 2 humidity, 3 temperature), 2 to 4 the size less one, 7 raise.
    return static_cast<uint8_t>(static_cast<int>(tool_) | (kSizes[size_] - 1) << 2 | (raise ? 0x80 : 0));
}

uint8_t BioBrush::smooth_command() const {
    return static_cast<uint8_t>(static_cast<int>(tool_) | (kSizes[size_] - 1) << 2 | 0x40);
}

const Image& BioBrush::picture() {
    if (drawn_) return panel_;
    panel_ = Image(kFrame.w, kFrame.h);
    draw_sprite(panel_, art_, kFrame, 0, 0);
    // The chosen size lights up over its button.
    draw_sprite(panel_, art_, {kLit.x + kSizeStep * size_, kLit.y, kLit.w, kLit.h}, kSizeAt.x + kSizeStep * size_,
                kSizeAt.y);
    // The chosen tool gets an outline.
    const Rect t{kToolAt.x + kToolStep * static_cast<int>(tool_), kToolAt.y, kToolAt.w, kToolAt.h};
    for (int i = 0; i < t.w; ++i) panel_.at(t.x + i, t.y) = panel_.at(t.x + i, t.y + t.h - 1) = 0xFFFFFFFFu;
    for (int i = 0; i < t.h; ++i) panel_.at(t.x, t.y + i) = panel_.at(t.x + t.w - 1, t.y + i) = 0xFFFFFFFFu;
    drawn_ = true;
    return panel_;
}

}  // namespace startopia
