// What one picture on the screen is made of: a 3D scene and flat pictures laid over it.
#pragma once
#include <vector>

#include <re/viewport.h>

#include "gfx/image.h"
#include "gfx/raster.h"

namespace startopia {

// A flat picture in window pixels, sampled nearest, its colours already weighted with its alpha.
struct Layer {
    const Image* image = nullptr;
    re::ViewRect dst;
};

struct Frame {
    float scale = 1, x = 0, y = 0;  // design pixels of the triangles to window pixels: window = x + design * scale
    std::vector<Triangle> triangles;
    std::vector<Layer> layers;
    // The textures of the triangles never change, so equal triangles give an equal scene.
    bool steady = false;
};

// The scene of the last steady frame: a menu that stands is rasterised once.
struct SceneCache {
    std::vector<Triangle> triangles;
    Image scene;
};

// The frame in software, into a picture of the window's size. The scene is rasterised in design pixels and scaled up.
void compose(const Frame& frame, Image& target, SceneCache* cache = nullptr);

}  // namespace startopia
