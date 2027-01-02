// How a disco is lit and what its flying lights look like (docs/mechanik.md, "Disco").
#include "world/station_disco.h"

#include <algorithm>
#include <cmath>

namespace startopia {
namespace {

constexpr float kToRadians = kPi / 1024;  // of a turn in 2048 steps

float length_of(const Vec3& v) {
    return std::sqrt(dot(v, v));
}

}  // namespace

// The exe, 0x5F1220: Direct3D spotlights with the values of DISCO_SPOT_X, _Y, _Z, _R, _G and _B.
std::array<DiscoSpot, 8> disco_spots(const DiscoPose& disco) {
    struct Lamp {
        float x, y;
        std::array<float, 3> colour;
    };
    static constexpr Lamp kLamps[4] = {{-1, -1, {1, 0, 0}}, {1, -1, {0, 1, 0}}, {-1, 1, {0, 0, 1}}, {1, 1, {1, 1, 0}}};
    static constexpr float kDown = 0.81f;
    const float length = std::sqrt(2 + kDown * kDown);
    std::array<DiscoSpot, 8> out{};
    for (size_t i = 0; i < out.size(); ++i) {
        const size_t droid = 2 + i / 4;
        const Lamp& lamp = kLamps[i % 4];
        const float a = disco.heading[droid] * kToRadians, c = std::cos(a), s = std::sin(a);
        out[i] = {disco.at[droid],
                  {(lamp.x * c + lamp.y * s) / length, (lamp.x * s - lamp.y * c) / length, kDown / length},
                  lamp.colour};
    }
    return out;
}

std::array<float, 3> disco_light(const Vec3& p, const Vec3& normal, const std::array<DiscoSpot, 8>& spots) {
    // ROOM_AMBIENT_DISCO, DISCO_SPOT_RANGE, _ATTEN, _THETA and _PHI.
    constexpr float kAmbient = 0.4f, kRange = 3500, kFade = 0.00079f, kInner = 0.1f, kOuter = 0.87f;
    static const float inner = std::cos(kInner / 2), outer = std::cos(kOuter / 2);
    std::array<float, 3> light{kAmbient, kAmbient, kAmbient};
    const float size = length_of(normal);
    for (const DiscoSpot& spot : spots) {
        const Vec3 way = p - Vec3{beside(spot.at.x, p.x), spot.at.y, spot.at.z};
        const float distance = length_of(way);
        if (size <= 0 || distance <= 0 || distance > kRange) continue;
        const float facing = -dot(normal, way) / (size * distance);
        const float cone = std::min(1.0f, (dot(spot.towards, way) / distance - outer) / (inner - outer));
        if (facing <= 0 || cone <= 0) continue;
        for (size_t k = 0; k < 3; ++k) light[k] += spot.colour[k] * facing * cone / (kFade * distance);
    }
    for (float& v : light) v = std::min(v, 1.0f);
    return light;
}

void light_by_disco(std::vector<WorldTriangle>& list, size_t first, const DiscoPose& disco) {
    const std::array<DiscoSpot, 8> spots = disco_spots(disco);
    for (size_t i = first; i < list.size(); ++i)
        for (WorldCorner& c : list[i].c)
            if (length_of(c.n) > 0) c.light = disco_light(c.p, c.n, spots);
}

// The exe, 0x60E2E0 and 0x60E5A0: the picture lies around the first light like a ball and turns with it.
void sparkle(std::vector<WorldTriangle>& list, size_t first, const DiscoPose& disco, const Image& dots) {
    constexpr float kTiles = 10, kCutoff = 5 / 255.0f;  // DISCO_FADE_CUTOFF
    if (disco.power < kCutoff) return;
    const float a = disco.heading[1] * kToRadians, c = std::cos(a), s = std::sin(a);
    for (size_t i = first, end = list.size(); i < end; ++i) {
        if (list[i].blend) continue;
        WorldTriangle t = list[i];
        t.texture = &dots, t.blend = true, t.thing = -1;
        float brightest = 0;
        for (WorldCorner& corner : t.c) {
            const Vec3 way = corner.p - Vec3{beside(disco.at[1].x, corner.p.x), disco.at[1].y, disco.at[1].z};
            const float distance = std::max(1.0f, length_of(way)), size = length_of(corner.n);
            const float spread = kTiles * (0.6f - 0.4f * way.z / distance) / distance;
            corner.u = (way.x * c + way.y * s) * spread, corner.v = (way.x * s - way.y * c) * spread;
            const float facing = size > 0 ? std::max(0.0f, -dot(corner.n, way) / (size * distance)) : 0;
            corner.light.fill(facing * disco.power);
            brightest = std::max(brightest, facing);
        }
        if (brightest > 0) list.push_back(t);
    }
}

const DiscoPose* disco_around(const std::vector<DiscoPose>& discos, const Vec3& place) {
    const int x = static_cast<int>(std::floor(place.x / kCellSize)),
              y = static_cast<int>(std::floor(place.y / kCellSize));
    for (const DiscoPose& disco : discos) {
        const int in = way_along(disco.floor.x, x);
        if (in >= 0 && in < disco.floor.along && y >= disco.floor.y && y < disco.floor.y + disco.floor.across)
            return &disco;
    }
    return nullptr;
}

// The exe, 0x6176D0: four short cones below each light, tilted outwards.
void disco_lamps(const Effects& effects, const Camera& camera, const DiscoPose& disco, std::vector<Triangle>& out) {
    constexpr float kAside = 72, kBelow = 26, kTilt = 290 * kToRadians, kFull = 39 / 255.0f, kHalf = 19 / 255.0f;
    static constexpr std::array<float, 3> kColours[4] = {
        {kFull, kHalf, kHalf}, {kHalf, kFull, kHalf}, {kFull, kFull, kHalf}, {kHalf, kHalf, kFull}};
    for (size_t droid = 1; droid < disco.at.size(); ++droid)
        for (size_t i = 0; i < 4; ++i) {
            const float a = (disco.heading[droid] - 256 + static_cast<float>(i) * 512) * kToRadians;
            const Vec3 aside{-std::sin(a), std::cos(a), 0};
            effects.lamp(camera, disco.at[droid] + aside * kAside + Vec3{0, 0, kBelow},
                         aside * std::sin(kTilt) + Vec3{0, 0, std::cos(kTilt)}, kColours[i], disco.round, out);
        }
}

}  // namespace startopia
