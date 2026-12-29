// Software triangles with a depth buffer: the 3D parts of the menus and the station. Same pixels on every machine.
#pragma once
#include <algorithm>
#include <vector>

#include "gfx/image.h"

namespace startopia {

// The size a 3D scene is projected to, and the distance in front of the eye below which it is cut off.
constexpr int kSceneWidth = 640, kSceneHeight = 480;
constexpr float kNear = 64;
// The original picks its mip levels a little sharper than the texel size asks for (its MIPMAPLODBIAS).
constexpr float kMipBias = -0.4f;

struct RasterVertex {
    float x = 0, y = 0;   // pixels
    float depth = 0;      // larger is nearer
    float q = 1;          // 1 / distance for a perspective view, 1 for a flat one
    float u = 0, v = 0;   // texture, repeating
    float light[3] = {};  // factor on the texture per channel r, g, b
};

// A triangle of a scene in kSceneWidth x kSceneHeight pixels.
struct Triangle {
    RasterVertex v[3];
    const Image* texture = nullptr;
    // Laid over the picture by the texel's alpha, its colour already weighted with it; writes no depth.
    bool blend = false;
    bool deep = false;  // with blend: writes its depth all the same, and hides what comes later
};

inline bool operator==(const RasterVertex& a, const RasterVertex& b) {
    return a.x == b.x && a.y == b.y && a.depth == b.depth && a.q == b.q && a.u == b.u && a.v == b.v &&
           std::equal(a.light, a.light + 3, b.light);
}

inline bool operator==(const Triangle& a, const Triangle& b) {
    return std::equal(a.v, a.v + 3, b.v) && a.texture == b.texture && a.blend == b.blend && a.deep == b.deep;
}

// Black picture, then the triangles in order with depth buffer; on solid ones texels that are more than half
// transparent are left out.
void draw_scene(const std::vector<Triangle>& triangles, Image& target);

class Raster {
public:
    explicit Raster(Image& target);
    void triangle(const RasterVertex (&v)[3], const Image& texture);
    bool cutout = false;  // leave out texels that are more than half transparent
    bool blend = false;   // see Triangle::blend
    bool deep = false;    // see Triangle::deep
    bool smooth = false;  // blend the four nearest texels instead of taking the nearest one

private:
    Image& target_;
    std::vector<float> depth_;
};

}  // namespace startopia
