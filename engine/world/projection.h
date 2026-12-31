// What the sub deck and the exterior share: the ring the grid is bent around, the step from view space to the picture,
// and where a model's textures lie.
#pragma once
#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "formats/ssm.h"
#include "gfx/image.h"
#include "gfx/raster.h"
#include "world/camera.h"

namespace startopia {

constexpr float kPi = 3.14159265f;
// Sixteen segments of sixteen cells of 256 units close the circle, and the floor rises along it.
constexpr float kRingRadius = 16 * 16 * 256.0f / (2 * kPi);

inline Vec3 operator+(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 operator-(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 operator*(const Vec3& a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// A point of the flat grid on the ring, seen from the ring's middle plane at x = origin.
Vec3 bend(const Vec3& p, float origin);

struct ViewCorner {
    Vec3 p;  // view space: right, down, forward
    float u, v;
    std::array<float, 3> light;
};

// Cuts off what is behind the camera, drops back faces and appends the rest.
void clip_and_project(const ViewCorner (&c)[3], const Image* picture, std::vector<Triangle>& out, bool blend = false);

// Where the ray through a pixel meets the floor, or a level so far above it: grid coordinates, nothing if it does not.
std::optional<Vec3> pick(const Camera& camera, int x, int y, float height = 0);
// pick() the other way round: the design pixel a point of the grid (z: minus its height) shows at. Nothing behind.
std::optional<std::array<int, 2>> screen_of(const Camera& camera, const Vec3& grid);
// How far along the camera's view a point of the grid lies.
float distance_ahead(const Camera& camera, const Vec3& grid);
// The depth (RasterVertex::depth) of a projected triangle at a design pixel, nothing beside it.
std::optional<float> depth_at(const Triangle& triangle, float x, float y);

// Beside the model, else one of the textures all models share in data/. Read once.
const Image& load_texture(std::map<std::string, Image>& textures, const std::string& data, const std::string& folder,
                          const std::string& name);

// With no alpha left, laying over (Triangle::blend) adds the colour: how the original draws its lights.
void make_glow(Image& image);

// The same picture as load_texture's, made to be added.
const Image& load_glow(std::map<std::string, Image>& textures, const std::string& data, const std::string& folder,
                       const std::string& name);

// A light that blinks, a mesh named "name*50/100+33": lit while (place + 4 * rounds of the game + 33) % 100 is at
// most 50, the game doing 6 rounds a second.
struct Blink {
    int on, period, shift;

    bool lit(double seconds) const;
};

// x: where the mesh's model is drawn along the ring, which gives the place.
Blink blink(const std::string& name, float x);

}  // namespace startopia
