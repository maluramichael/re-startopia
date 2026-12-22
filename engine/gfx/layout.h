// Where things go in a window of any size. The game's screens are designed for 640x480 ("design pixels"): a 3D view
// fills the whole window and shows more to the sides, the 2D interface is scaled by one factor chosen from the window
// and keeps to the corners and edges it belongs to. No window here: tests compute hits with it.
#pragma once
#include <re/viewport.h>

#include "gfx/canvas.h"

namespace startopia {

constexpr int kScreenWidth = 640, kScreenHeight = 480;

struct Layout {
    int width = kScreenWidth, height = kScreenHeight;        // the window's client area
    float scale = 1, x = 0, y = 0;                           // the scene: window = x + design * scale
    float ui = 1;                                            // the interface: window = interface * ui
    int ui_width = kScreenWidth, ui_height = kScreenHeight;  // the window in interface pixels

    // A rectangle of the interface in window pixels.
    re::ViewRect place(const Rect& r) const;
    // The 640x480 picture in window pixels, where the scene has it.
    re::ViewRect design() const;
    // A window pixel in design pixels of the scene, and in interface pixels.
    int scene_x(int window_x) const;
    int scene_y(int window_y) const;
    int ui_x(int window_x) const;
    int ui_y(int window_y) const;
};

// The interface factor is that of re::fit_view over 640x480: integer asks for the nearest whole factor that cuts off at
// most about 10 %, but never loses more than a quarter of the size by rounding down. max_ui caps it, 0: no cap.
// menu: the scene is the backdrop of the interface (the ship holds the buttons) and is scaled with it, both centred;
// else it fills the window's height, or width in a window narrower than 4:3.
Layout make_layout(int width, int height, int max_ui, bool integer, bool menu);

}  // namespace startopia
