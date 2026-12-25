// The panel of the bio deck: what the land brush changes and how wide it is (docs/architecture.md, "Bio deck land").
#pragma once
#include <cstdint>
#include <string>

#include "gfx/canvas.h"
#include "gfx/image.h"

namespace startopia {

class BioBrush {
public:
    // The four tools of the panel, in its order, and the brush sizes of its five buttons (Land::command's size 1 to 8).
    // assumption: what each tool changes and the sizes are not read from the original, only the panel's art.
    enum class Tool { kLand, kWater, kHumidity, kTemperature };
    static constexpr int kSizes[5] = {1, 2, 4, 6, 8};

    explicit BioBrush(const std::string& game_dir);

    // The panel in the interface's pixels: at the left edge, above the bottom.
    static Rect where(int ui_height);
    // The buttons on it: tool 0 to 3 in Tool's order, size 0 to 4.
    static Rect tool_button(int tool, int ui_height);
    static Rect size_button(int size, int ui_height);
    // A click at those pixels; true if it was on the panel.
    bool press(int x, int y, int ui_height);
    // The command byte of Land::command for a click on the land: raise or lower.
    uint8_t command(bool raise) const;
    // Smoothing instead of raising or lowering (the original's bit 6).
    uint8_t smooth_command() const;

    Tool tool() const { return tool_; }
    int size_index() const { return size_; }
    // The panel's picture with the chosen tool and size lit.
    const Image& picture();

private:
    Image art_, panel_;
    Tool tool_ = Tool::kLand;
    int size_ = 1;
    bool drawn_ = false;
};

}  // namespace startopia
