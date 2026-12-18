// Software triangles with a depth buffer, for the few 3D things the menus show. Same pixels on every machine.
#pragma once
#include <vector>

#include "gfx/image.h"

namespace startopia {

struct RasterVertex {
    float x = 0, y = 0;    // pixels
    float depth = 0;       // larger is nearer
    float u = 0, v = 0;    // texture, repeating
    float light[3] = {};   // factor on the texture per channel r, g, b
    float ru = 0, rv = 0;  // reflection map
};

class Raster {
public:
    explicit Raster(Image& target);
    // reflection may be null; strength scales what it adds.
    void triangle(const RasterVertex (&v)[3], const Image& texture, const Image* reflection, float strength);

private:
    Image& target_;
    std::vector<float> depth_;
};

}  // namespace startopia
