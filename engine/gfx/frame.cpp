#include "gfx/frame.h"

#include <algorithm>
#include <cmath>

#include "gfx/canvas.h"

namespace startopia {

void compose(const Frame& frame, Image& target, SceneCache* cache) {
    std::fill(target.px.begin(), target.px.end(), 0xFF000000u);
    if (!frame.triangles.empty() && frame.scale > 0) {
        // The window in design pixels, so that only as much is rasterised as the original would.
        const int width = std::max(1, static_cast<int>(std::lround(target.w / frame.scale)));
        const int height = std::max(1, static_cast<int>(std::lround(target.h / frame.scale)));
        std::vector<Triangle> moved = frame.triangles;
        for (Triangle& t : moved)
            for (RasterVertex& v : t.v) v.x += frame.x / frame.scale, v.y += frame.y / frame.scale;
        SceneCache once;
        SceneCache& kept = frame.steady && cache ? *cache : once;
        if (kept.scene.w != width || kept.scene.h != height || kept.triangles != moved) {
            kept.scene = Image(width, height);
            draw_scene(moved, kept.scene);
            kept.triangles = std::move(moved);
        }
        const std::vector<int> columns = nearest_map(width, target.w), rows = nearest_map(height, target.h);
        for (int y = 0; y < target.h; ++y)
            for (int x = 0; x < target.w; ++x) target.at(x, y) = kept.scene.at(columns[x], rows[y]);
    }
    for (const Layer& layer : frame.layers) {
        const Image& src = *layer.image;
        const re::ViewRect& dst = layer.dst;
        if (dst.w <= 0 || dst.h <= 0) continue;
        const std::vector<int> columns = nearest_map(src.w, dst.w), rows = nearest_map(src.h, dst.h);
        for (int y = std::max(dst.y, 0); y < std::min(dst.y + dst.h, target.h); ++y) {
            const int sy = rows[y - dst.y];
            for (int x = std::max(dst.x, 0); x < std::min(dst.x + dst.w, target.w); ++x) {
                const uint32_t pixel = src.at(columns[x - dst.x], sy);
                if (pixel >> 24) target.at(x, y) = over(target.at(x, y), pixel);
            }
        }
    }
}

}  // namespace startopia
