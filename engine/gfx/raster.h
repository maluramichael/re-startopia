// Software triangles with a depth buffer: the 3D parts of the menus and the station. Same pixels on every machine.
#pragma once
#include <vector>

#include "gfx/image.h"

namespace startopia {

// The size a 3D scene is projected to, and the distance in front of the eye below which it is cut off.
constexpr int kSceneWidth = 640, kSceneHeight = 480;
constexpr float kNear = 64;

struct RasterVertex {
    float x = 0, y = 0;    // pixels
    float depth = 0;       // larger is nearer
    float q = 1;           // 1 / distance for a perspective view, 1 for a flat one
    float u = 0, v = 0;    // texture, repeating
    float light[3] = {};   // factor on the texture per channel r, g, b
    float ru = 0, rv = 0;  // reflection map
};

// A triangle of a scene in kSceneWidth x kSceneHeight pixels, only light[0] to [2] and the first texture used.
struct Triangle {
    RasterVertex v[3];
    const Image* texture = nullptr;
};

// Black picture, then the triangles with depth buffer; texels that are more than half transparent are left out.
void draw_scene(const std::vector<Triangle>& triangles, Image& target);

class Raster {
public:
    explicit Raster(Image& target);
    // reflection may be null; strength scales what it adds.
    void triangle(const RasterVertex (&v)[3], const Image& texture, const Image* reflection, float strength);
    bool cutout = false;  // leave out texels that are more than half transparent

private:
    Image& target_;
    std::vector<float> depth_;
};

}  // namespace startopia
