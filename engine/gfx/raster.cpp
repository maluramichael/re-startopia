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

// The four texels around the point, weighted by distance, as a graphics card's linear filter does; wraps around.
uint32_t filtered(const Image& t, float u, float v) {
    const float x = (u - std::floor(u)) * t.w - 0.5f, y = (v - std::floor(v)) * t.h - 0.5f;
    const int x0 = static_cast<int>(std::floor(x)), y0 = static_cast<int>(std::floor(y));
    const float fx = x - x0, fy = y - y0;
    const int left = (x0 + t.w) % t.w, right = (x0 + 1) % t.w, top = (y0 + t.h) % t.h, bottom = (y0 + 1) % t.h;
    const uint32_t a = t.at(left, top), b = t.at(right, top), c = t.at(left, bottom), d = t.at(right, bottom);
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const float upper = (a >> shift & 255) * (1 - fx) + (b >> shift & 255) * fx;
        const float lower = (c >> shift & 255) * (1 - fx) + (d >> shift & 255) * fx;
        out |= static_cast<uint32_t>(std::lround(upper * (1 - fy) + lower * fy)) << shift;
    }
    return out;
}

}  // namespace

Raster::Raster(Image& target) : target_(target), depth_(target.px.size(), -1e30f) {}

void Raster::triangle(const RasterVertex (&v)[3], const Image& texture) {
    const float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y);
    if (area == 0) return;
    const float min_x = std::min({v[0].x, v[1].x, v[2].x}), max_x = std::max({v[0].x, v[1].x, v[2].x});
    const float min_y = std::min({v[0].y, v[1].y, v[2].y}), max_y = std::max({v[0].y, v[1].y, v[2].y});
    // Clamped before the conversion: a corner close to the camera lands far outside the picture.
    const auto clamp = [](float f, int limit) { return static_cast<int>(std::min(std::max(f, 0.0f), float(limit))); };
    const int x0 = clamp(std::floor(min_x), target_.w), x1 = clamp(std::ceil(max_x), target_.w - 1);
    const int y0 = clamp(std::floor(min_y), target_.h), y1 = clamp(std::ceil(max_y), target_.h - 1);
    // How u * q, v * q and q change from one pixel to the next, for the choice of the mip level.
    const float along_x[3] = {(v[1].y - v[2].y) / area, (v[2].y - v[0].y) / area, (v[0].y - v[1].y) / area};
    const float along_y[3] = {(v[2].x - v[1].x) / area, (v[0].x - v[2].x) / area, (v[1].x - v[0].x) / area};
    float ux = 0, uy = 0, vx = 0, vy = 0, qx = 0, qy = 0;
    for (int i = 0; i < 3; ++i) {
        ux += along_x[i] * v[i].u * v[i].q * texture.w, uy += along_y[i] * v[i].u * v[i].q * texture.w;
        vx += along_x[i] * v[i].v * v[i].q * texture.h, vy += along_y[i] * v[i].v * v[i].q * texture.h;
        qx += along_x[i] * v[i].q, qy += along_y[i] * v[i].q;
    }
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
            if (depth < stored) continue;
            // Texture coordinates and light are corrected for perspective, as a graphics card does.
            const float q = mix(v[0].q, v[1].q, v[2].q);
            const auto seen = [&](float a, float b, float c) { return mix(a * v[0].q, b * v[1].q, c * v[2].q) / q; };
            const float u = seen(v[0].u, v[1].u, v[2].u), w = seen(v[0].v, v[1].v, v[2].v);
            uint32_t t = 0;
            if (smooth) {
                // Texels per pixel along the screen's two directions; the level whose texels come closest to one, after
                // the bias.
                const float tu = u * texture.w, tv = w * texture.h;
                const float dux = ux - tu * qx, dvx = vx - tv * qx, duy = uy - tu * qy, dvy = vy - tv * qy;
                const float rho = std::max(dux * dux + dvx * dvx, duy * duy + dvy * dvy) / (q * q);
                const float lod = rho > 1 ? 0.5f * std::log2(rho) + kMipBias : 0;
                const int level = lod > 0.5f ? static_cast<int>(std::lround(lod)) : 0;
                const int last = static_cast<int>(texture.smaller.size());
                t = filtered(level && last ? texture.smaller[std::min(level, last) - 1] : texture, u, w);
            } else {
                t = sample(texture, u, w);
            }
            if (cutout && !blend && (t >> 24) < 128) continue;
            if (!blend || deep) stored = depth;
            // What is left of the picture underneath.
            const float under = blend ? 1 - (t >> 24) / 255.0f : 0;
            uint32_t out = 0xFF000000u;
            for (int c = 0; c < 3; ++c) {
                const int shift = 16 - 8 * c;
                const float value = (t >> shift & 255) * seen(v[0].light[c], v[1].light[c], v[2].light[c]) +
                                    (target_.at(x, y) >> shift & 255) * under;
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
    raster.smooth = true;
    for (const Triangle& t : triangles) {
        raster.blend = t.blend, raster.deep = t.deep;
        raster.triangle(t.v, *t.texture);
    }
}

}  // namespace startopia
