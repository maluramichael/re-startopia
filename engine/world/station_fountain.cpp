// The water of a Plaza Fountain (the exe, 0x624910 and 0x6250F0): four jets, each a dome of spray over a small pool.
#include <algorithm>
#include <cmath>

#include "world/station_parts.h"

namespace startopia {
namespace {

constexpr float kUnit = kPi / 1024;                  // of 2048 per turn
constexpr float kFromMiddle = 768, kRim = 145;       // where a jet stands, and how high over the floor
constexpr float kJet = 8, kSpray = 48, kPool = 105;  // radii

// The side of a cone that stands upright, seen from both sides. The picture runs up it, from `slid` on by one, and
// half way round it.
struct Spout {
    Vec3 foot;
    float high, low_radius, high_radius, slid, bright;
};

void draw_spout(const Camera& camera, const Spout& spout, const Image& picture, std::vector<Triangle>& out) {
    constexpr int kSides = 16;
    const auto seen = view_of(camera);
    const std::array<float, 3> light{spout.bright, spout.bright, spout.bright};
    ViewCorner last[2], now[2];
    for (int i = 0; i <= kSides; ++i) {
        const float angle = static_cast<float>(i) * 2 * kPi / kSides, v = static_cast<float>(i) / (2 * kSides);
        const Vec3 aside{std::cos(angle), std::sin(angle), 0};
        now[0] = {seen(spout.foot + aside * spout.low_radius), spout.slid, v, light};
        now[1] = {seen(spout.foot + aside * spout.high_radius + Vec3{0, 0, -spout.high}), spout.slid + 1, v, light};
        // Of each pair the one that turns its back is dropped.
        for (const bool back : {false, true}) {
            if (!i) break;
            clip_and_project({last[0], back ? last[1] : now[1], back ? now[1] : last[1]}, &picture, out, true);
            clip_and_project({last[0], back ? now[1] : now[0], back ? now[0] : now[1]}, &picture, out, true);
        }
        last[0] = now[0], last[1] = now[1];
    }
}

// How far the picture has slid after so many rounds, 0 to 1.
float slid(float round, float speed) {
    return std::fmod(round * speed / 256, 1.0f);
}

void draw_jet(const Camera& camera, Vec3 mouth, const FountainPose& pose, const Image& picture,
              std::vector<Triangle>& out) {
    // The pool rises a little with the water; its waves run outwards.
    const Vec3 pool{mouth.x, mouth.y, mouth.z + 16 * std::cos(pose.level * kUnit) - 10};
    draw_spout(camera, {pool, 5, kPool, kJet, slid(pose.round, 6), pose.level / 255}, picture, out);
    // The nearer the camera, the more shells the dome has, and the darker is each.
    const Vec3 away = Vec3{beside(mouth.x, camera.position.x), mouth.y, mouth.z} - camera.position;
    const float near_by = std::clamp((4096 - std::sqrt(dot(away, away))) / (4096 - 256), 0.0f, 1.0f);
    const int shells = static_cast<int>(std::lround(32 * near_by)) + 3;
    float bright = static_cast<float>(std::min(255, 870 / shells));
    bright = std::max(1.0f, bright * std::min(1.0f, pose.level / 127)) / 255;
    for (int i = 0; i < shells; ++i) {
        const float angle = (static_cast<float>(i) + 0.5f) * 512 / static_cast<float>(shells) * kUnit;
        draw_spout(
            camera,
            {mouth, pose.level / 2 * std::sin(angle), kJet, kSpray * std::cos(angle), slid(pose.round, 32), bright},
            picture, out);
    }
}

}  // namespace

std::vector<FountainPose> fountains(const World& world, float fraction, Deck deck) {
    std::vector<FountainPose> out;
    for (const Room& room : world.rooms()) {
        const Fountain& water = room.fountain;
        if (room.at.type != "fountain" || room.at.deck != deck || !(water.level || water.before)) continue;
        const float level =
            static_cast<float>(water.before) + static_cast<float>(water.level - water.before) * fraction;
        out.push_back({room_position(room.at), level, static_cast<float>(world.round()) + fraction});
    }
    return out;
}

void draw_fountain(const Camera& camera, const FountainPose& pose, const Image& picture, std::vector<Triangle>& out) {
    for (const Vec3& to : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, -1, 0}})
        draw_jet(camera, pose.foot + to * kFromMiddle + Vec3{0, 0, -kRim}, pose, picture, out);
}

}  // namespace startopia
