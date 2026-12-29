#include "gfx/raster.h"

#include <algorithm>
#include <cmath>

namespace startopia {
namespace {

// Per pixel, std::floor, std::lround, std::log2 and the conversions to and from unsigned are function calls in the 32
// bit build. The forms here give the same results without them.
float down(float f) {
    if (!(std::abs(f) < 8388608.0f)) return f;  // no fraction left to cut off, or not a number
    const float whole = static_cast<float>(static_cast<int>(f));
    return whole > f ? whole - 1 : whole;
}

// std::lround for f >= 0.
int nearest(float f) {
    const int whole = static_cast<int>(f);
    return f - whole >= 0.5f ? whole + 1 : whole;
}

int channel(uint32_t pixel, int shift) {
    return static_cast<int>(pixel >> shift & 255);
}

// The mip level for rho, the square of the texels per pixel: the one whose texels come closest to one, after the bias.
int level_of(float rho) {
    const float lod = rho > 1 ? 0.5f * std::log2(rho) + kMipBias : 0;
    return lod > 0.5f ? nearest(lod) : 0;
}

// The smallest rho of each level from 1 on, found once with level_of itself.
struct Levels {
    static constexpr int kCount = 15;  // the levels of a texture of 32768 texels
    float from[kCount] = {};
    Levels() {
        for (int i = 0; i < kCount; ++i) {
            float rho = std::pow(4.0f, i + 0.5f - kMipBias);
            while (level_of(rho) > i) rho = std::nextafter(rho, 0.0f);
            while (level_of(rho) <= i) rho = std::nextafter(rho, 2 * rho);
            from[i] = rho;
        }
    }
};
const Levels kLevels;

// Nearest texel; the textures are about as large as what they cover here.
uint32_t sample(const Image& t, float u, float v) {
    const int x = static_cast<int>((u - down(u)) * t.w), y = static_cast<int>((v - down(v)) * t.h);
    return t.at(std::min(x, t.w - 1), std::min(y, t.h - 1));
}

// The four texels around the point, weighted by distance, as a graphics card's linear filter does; wraps around.
uint32_t filtered(const Image& t, float u, float v) {
    const float x = (u - down(u)) * t.w - 0.5f, y = (v - down(v)) * t.h - 0.5f;
    const int x0 = static_cast<int>(down(x)), y0 = static_cast<int>(down(y));
    const float fx = x - x0, fy = y - y0;
    // x0 is -1 .. w - 1: wrapped by comparing, a division per texel is slow.
    const int left = x0 < 0 ? t.w - 1 : x0, right = left + 1 < t.w ? left + 1 : 0;
    const int top = y0 < 0 ? t.h - 1 : y0, bottom = top + 1 < t.h ? top + 1 : 0;
    const uint32_t a = t.at(left, top), b = t.at(right, top), c = t.at(left, bottom), d = t.at(right, bottom);
    uint32_t out = 0;
    for (int shift = 0; shift < 32; shift += 8) {
        const float upper = channel(a, shift) * (1 - fx) + channel(b, shift) * fx;
        const float lower = channel(c, shift) * (1 - fx) + channel(d, shift) * fx;
        out |= static_cast<uint32_t>(nearest(upper * (1 - fy) + lower * fy)) << shift;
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
                // Texels per pixel along the screen's two directions.
                const float tu = u * texture.w, tv = w * texture.h;
                const float dux = ux - tu * qx, dvx = vx - tv * qx, duy = uy - tu * qy, dvy = vy - tv * qy;
                const float rho = std::max(dux * dux + dvx * dvx, duy * duy + dvy * dvy) / (q * q);
                const int last = std::min(static_cast<int>(texture.smaller.size()), Levels::kCount);
                int level = 0;
                while (level < last && rho >= kLevels.from[level]) ++level;
                t = filtered(level ? texture.smaller[level - 1] : texture, u, w);
            } else {
                t = sample(texture, u, w);
            }
            if (cutout && !blend && (t >> 24) < 128) continue;
            if (!blend || deep) stored = depth;
            // What is left of the picture underneath.
            const float under = blend ? 1 - channel(t, 24) / 255.0f : 0;
            uint32_t out = 0xFF000000u;
            for (int c = 0; c < 3; ++c) {
                const int shift = 16 - 8 * c;
                const float value = channel(t, shift) * seen(v[0].light[c], v[1].light[c], v[2].light[c]) +
                                    channel(target_.at(x, y), shift) * under;
                out |= static_cast<uint32_t>(static_cast<int>(std::min(value, 255.0f))) << shift;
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
