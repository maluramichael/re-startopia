#include "gfx/layout.h"

#include <algorithm>
#include <cmath>

namespace startopia {
namespace {

int lround_int(float f) {
    return static_cast<int>(std::lround(f));
}

int down(float f) {
    return static_cast<int>(std::floor(f));
}

}  // namespace

re::ViewRect Layout::place(const Rect& r) const {
    // From the first window pixel whose middle is inside, as ui_x and ui_y count them.
    const auto edge = [this](int v) { return static_cast<int>(std::ceil(v * ui - 0.5f)); };
    const int left = edge(r.x), top = edge(r.y);
    return {left, top, edge(r.x + r.w) - left, edge(r.y + r.h) - top};
}

re::ViewRect Layout::design() const {
    return {lround_int(x), lround_int(y), lround_int(kScreenWidth * scale), lround_int(kScreenHeight * scale)};
}

// Through the middle of the window pixel, as the pictures are sampled: else a click lands one off at some factors.
int Layout::scene_x(int window_x) const {
    return down((window_x + 0.5f - x) / scale);
}

int Layout::scene_y(int window_y) const {
    return down((window_y + 0.5f - y) / scale);
}

int Layout::ui_x(int window_x) const {
    return down((window_x + 0.5f) / ui);
}

int Layout::ui_y(int window_y) const {
    return down((window_y + 0.5f) / ui);
}

Layout make_layout(int width, int height, int max_ui, bool integer, bool menu) {
    Layout l;
    l.width = std::max(width, 1), l.height = std::max(height, 1);
    l.ui = static_cast<float>(re::fit_view(kScreenWidth, kScreenHeight, l.width, l.height, integer).w) / kScreenWidth;
    if (max_ui > 0) l.ui = std::min(l.ui, static_cast<float>(max_ui));
    l.ui = std::max(l.ui, 1.0f / kScreenWidth);
    l.ui_width = down(l.width / l.ui), l.ui_height = down(l.height / l.ui);
    l.scale = menu ? l.ui
                   : std::min(static_cast<float>(l.width) / kScreenWidth, static_cast<float>(l.height) / kScreenHeight);
    l.x = (l.width - kScreenWidth * l.scale) / 2, l.y = (l.height - kScreenHeight * l.scale) / 2;
    if (menu) l.x = std::floor(l.x), l.y = std::floor(l.y);  // whole pixels keep the pictures sharp
    return l;
}

}  // namespace startopia
