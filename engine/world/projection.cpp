#include <re/ci_path.h>

#include "world/projection.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>

#include "core/bytes.h"
#include "formats/dds.h"

namespace startopia {
namespace {

RasterVertex project(const ViewCorner& c) {
    RasterVertex out;
    out.q = 1 / c.p.z;
    // The original samples a pixel at its whole coordinates, Raster half a pixel further on.
    out.x = kSceneWidth / 2.0f + 0.5f + Camera::kFocal * c.p.x * out.q;
    out.y = kSceneHeight / 2.0f + 0.5f + Camera::kFocal * c.p.y * out.q;
    out.depth = out.q;
    out.u = c.u;
    out.v = c.v;
    for (int i = 0; i < 3; ++i) out.light[i] = c.light[i];
    return out;
}

// From the eye to a point of the grid, on the ring.
Vec3 from_eye(const Camera& camera, const Vec3& grid) {
    const Vec3 eye = camera.position;
    const float angle = (grid.x - eye.x) / kRingRadius, radius = kRingRadius + grid.z;
    return {radius * std::sin(angle), grid.y - eye.y, radius * std::cos(angle) - (eye.z + kRingRadius)};
}

}  // namespace

std::optional<Vec3> pick(const Camera& camera, int x, int y, float height) {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    // The reverse of the projection, which puts the middle of the picture half a pixel on (world/projection.cpp).
    const float sx = (x - kSceneWidth / 2.0f) / Camera::kFocal, sy = (y - kSceneHeight / 2.0f) / Camera::kFocal;
    const Vec3 ray{forward.x + right.x * sx + down.x * sy, forward.y + right.y * sx + down.y * sy,
                   forward.z + right.z * sx + down.z * sy};
    // A level of the deck is a cylinder around the station's axis, and the eye is inside it.
    const float centre = eye.z + kRingRadius, radius = kRingRadius - height;
    const float a = ray.x * ray.x + ray.z * ray.z, b = 2 * ray.z * centre, c = centre * centre - radius * radius;
    if (c >= 0 || a <= 0) return std::nullopt;
    const float t = (-b + std::sqrt(b * b - 4 * a * c)) / (2 * a);
    const float angle = std::atan2(t * ray.x, centre + t * ray.z);
    return Vec3{eye.x + angle * kRingRadius, eye.y + t * ray.y, -height};
}

std::optional<std::array<int, 2>> screen_of(const Camera& camera, const Vec3& grid) {
    const Vec3 to = from_eye(camera, grid);
    const float depth = dot(to, camera.forward());
    if (depth <= 1) return std::nullopt;
    return std::array<int, 2>{static_cast<int>(kSceneWidth / 2.0f + Camera::kFocal * dot(to, camera.right()) / depth),
                              static_cast<int>(kSceneHeight / 2.0f + Camera::kFocal * dot(to, camera.down()) / depth)};
}

float distance_ahead(const Camera& camera, const Vec3& grid) {
    return dot(from_eye(camera, grid), camera.forward());
}

std::optional<float> depth_at(const Triangle& triangle, float x, float y) {
    const RasterVertex* v = triangle.v;
    const float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y);
    const float b0 = ((v[1].x - x) * (v[2].y - y) - (v[2].x - x) * (v[1].y - y)) / area;
    const float b1 = ((v[2].x - x) * (v[0].y - y) - (v[0].x - x) * (v[2].y - y)) / area;
    const float b2 = 1 - b0 - b1;
    if (b0 < 0 || b1 < 0 || b2 < 0) return std::nullopt;
    return v[0].depth * b0 + v[1].depth * b1 + v[2].depth * b2;
}

Vec3 bend(const Vec3& p, float origin) {
    const float angle = (p.x - origin) / kRingRadius, radius = kRingRadius + p.z;
    return {radius * std::sin(angle), p.y, radius * std::cos(angle) - kRingRadius};
}

void clip_and_project(const ViewCorner (&c)[3], const Image* picture, std::vector<Triangle>& out, bool blend) {
    ViewCorner kept[4];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const ViewCorner &a = c[i], &b = c[(i + 1) % 3];
        if (a.p.z >= kNear) kept[count++] = a;
        if ((a.p.z >= kNear) != (b.p.z >= kNear)) {
            const float t = (kNear - a.p.z) / (b.p.z - a.p.z);
            const auto mix = [t](float x, float y) { return x + (y - x) * t; };
            std::array<float, 3> light;
            for (int k = 0; k < 3; ++k) light[k] = mix(a.light[k], b.light[k]);
            kept[count++] = {{mix(a.p.x, b.p.x), mix(a.p.y, b.p.y), kNear}, mix(a.u, b.u), mix(a.v, b.v), light};
        }
    }
    for (int i = 2; i < count; ++i) {
        const Triangle t{{project(kept[0]), project(kept[i - 1]), project(kept[i])}, picture, blend};
        // Only the front side of a face is seen: the near walls open the view into the segment.
        const float area =
            (t.v[1].x - t.v[0].x) * (t.v[2].y - t.v[0].y) - (t.v[2].x - t.v[0].x) * (t.v[1].y - t.v[0].y);
        if (area < 0) out.push_back(t);
    }
}

const Image& load_texture(std::map<std::string, Image>& textures, const std::string& data, const std::string& folder,
                          const std::string& name) {
    std::string path = folder + name + ".ddt";
    if (!std::ifstream(re::ci_path(path))) path = data + name + ".ddt";
    auto it = textures.find(path);
    if (it == textures.end()) it = textures.emplace(path, decode_dds(read_file(path))).first;
    return it->second;
}

void make_glow(Image& image) {
    for (uint32_t& p : image.px) p &= 0x00FFFFFF;
    for (Image& level : image.smaller) make_glow(level);
}

const Image& load_glow(std::map<std::string, Image>& textures, const std::string& data, const std::string& folder,
                       const std::string& name) {
    const std::string key = "glow:" + folder + name;
    auto it = textures.find(key);
    if (it == textures.end()) {
        it = textures.emplace(key, load_texture(textures, data, folder, name)).first;
        make_glow(it->second);
    }
    return it->second;
}

bool Blink::lit(double seconds) const {
    return (std::llround(std::max(seconds, 0.0) * 24) + shift) % period <= on;
}

Blink blink(const std::string& name, float x) {
    int on = 0, period = 0, offset = 0;
    const size_t star = name.find('*');
    if (star == std::string::npos || std::sscanf(name.c_str() + star, "*%d/%d+%d", &on, &period, &offset) != 3 ||
        period <= 0 || offset < 0)
        throw std::runtime_error("unreadable blinking mesh name " + name);
    const int at = static_cast<int>(std::lround(x));
    return {on, period, (((at / 2 + at) & 0xFFF) * period >> 12) + offset};
}

}  // namespace startopia
