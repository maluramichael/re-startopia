#include "gfx/raster.h"

#include <algorithm>
#include <cmath>

namespace startopia {
namespace {

// Nearest texel; the textures are about as large as what they cover here.
uint32_t sample(const Image& t, float u, float v) {
    const int x = static_cast<int>((u - std::floor(u)) * t.w), y = static_cast<int>((v - std::floor(v)) * t.h);
    return t.at(std::min(x, t.w - 1), std::min(y, t.h - 1));
}

}  // namespace

Raster::Raster(Image& target) : target_(target), depth_(target.px.size(), -1e30f) {}

void Raster::triangle(const RasterVertex (&v)[3], const Image& texture, const Image* reflection, float strength) {
    const float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y);
    if (area == 0) return;
    const float min_x = std::min({v[0].x, v[1].x, v[2].x}), max_x = std::max({v[0].x, v[1].x, v[2].x});
    const float min_y = std::min({v[0].y, v[1].y, v[2].y}), max_y = std::max({v[0].y, v[1].y, v[2].y});
    // Clamped before the conversion: a corner close to the camera lands far outside the picture.
    const auto clamp = [](float f, int limit) { return static_cast<int>(std::min(std::max(f, 0.0f), float(limit))); };
    const int x0 = clamp(std::floor(min_x), target_.w), x1 = clamp(std::ceil(max_x), target_.w - 1);
    const int y0 = clamp(std::floor(min_y), target_.h), y1 = clamp(std::ceil(max_y), target_.h - 1);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            // Barycentric weights; all three of one sign means inside, whatever the winding.
            const float b0 = ((v[1].x - px) * (v[2].y - py) - (v[2].x - px) * (v[1].y - py)) / area;
            const float b1 = ((v[2].x - px) * (v[0].y - py) - (v[0].x - px) * (v[2].y - py)) / area;
            const float b2 = 1.0f - b0 - b1;
            if (b0 < -1e-5f || b1 < -1e-5f || b2 < -1e-5f) continue;
            const auto mix = [&](float a, float b, float c) { return a * b0 + b * b1 + c * b2; };
            const float depth = mix(v[0].depth, v[1].depth, v[2].depth);
            float& stored = depth_[static_cast<size_t>(y) * target_.w + x];
            if (depth <= stored) continue;
            // Texture coordinates are corrected for perspective.
            const float q = mix(v[0].q, v[1].q, v[2].q);
            const auto seen = [&](float a, float b, float c) { return mix(a * v[0].q, b * v[1].q, c * v[2].q) / q; };
            const uint32_t t = sample(texture, seen(v[0].u, v[1].u, v[2].u), seen(v[0].v, v[1].v, v[2].v));
            if (cutout && (t >> 24) < 128) continue;
            stored = depth;
            const uint32_t r =
                reflection ? sample(*reflection, seen(v[0].ru, v[1].ru, v[2].ru), seen(v[0].rv, v[1].rv, v[2].rv)) : 0;
            uint32_t out = 0xFF000000u;
            for (int c = 0; c < 3; ++c) {
                const int shift = 16 - 8 * c;
                const float value = (t >> shift & 255) * mix(v[0].light[c], v[1].light[c], v[2].light[c]) +
                                    (r >> shift & 255) * strength;
                out |= static_cast<uint32_t>(std::min(value, 255.0f)) << shift;
            }
            target_.at(x, y) = out;
        }
    }
}

void draw_scene(const std::vector<Triangle>& triangles, Image& target) {
    std::fill(target.px.begin(), target.px.end(), 0xFF000000u);
    Raster raster(target);
    raster.cutout = true;
    for (const Triangle& t : triangles) raster.triangle(t.v, *t.texture, nullptr, 0);
}

}  // namespace startopia
