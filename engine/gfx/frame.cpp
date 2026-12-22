#include "gfx/frame.h"

#include <algorithm>
#include <cmath>

#include "gfx/canvas.h"

namespace startopia {

void compose(const Frame& frame, Image& target) {
    std::fill(target.px.begin(), target.px.end(), 0xFF000000u);
    if (!frame.triangles.empty() && frame.scale > 0) {
        // The window in design pixels, so that only as much is rasterised as the original would.
        Image scene(std::max(1, static_cast<int>(std::lround(target.w / frame.scale))),
                    std::max(1, static_cast<int>(std::lround(target.h / frame.scale))));
        std::vector<Triangle> moved = frame.triangles;
        for (Triangle& t : moved)
            for (RasterVertex& v : t.v) v.x += frame.x / frame.scale, v.y += frame.y / frame.scale;
        draw_scene(moved, scene);
        for (int y = 0; y < target.h; ++y) {
            const int sy = static_cast<int>((2LL * y + 1) * scene.h / (2LL * target.h));
            for (int x = 0; x < target.w; ++x)
                target.at(x, y) = scene.at(static_cast<int>((2LL * x + 1) * scene.w / (2LL * target.w)), sy);
        }
    }
    for (const Layer& layer : frame.layers) {
        const Image& src = *layer.image;
        const re::ViewRect& dst = layer.dst;
        if (dst.w <= 0 || dst.h <= 0) continue;
        for (int y = std::max(dst.y, 0); y < std::min(dst.y + dst.h, target.h); ++y) {
            const int sy = static_cast<int>((2LL * (y - dst.y) + 1) * src.h / (2LL * dst.h));
            for (int x = std::max(dst.x, 0); x < std::min(dst.x + dst.w, target.w); ++x) {
                const uint32_t pixel = src.at(static_cast<int>((2LL * (x - dst.x) + 1) * src.w / (2LL * dst.w)), sy);
                if (pixel >> 24) target.at(x, y) = over(target.at(x, y), pixel);
            }
        }
    }
}

}  // namespace startopia
