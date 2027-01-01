#include "world/camera.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace startopia {
namespace {

constexpr float kRadians = 3.14159265f / 1024;  // per angle unit

// The named values of the original (docs/camera.md).
constexpr float kKeyMove = 25, kWheelMove = 150, kScrollDamping = 0.23f, kRotationDamping = 0.23f;
constexpr float kLookYaw = -0.2f, kLookPitch = 0.2f;
constexpr float kGlideSpeed = 80;
constexpr int kGlideTurn = 10;
constexpr float kLowest = 100;  // height above the floor
constexpr float kMinY = 220;

// -1024 to 1023: the short way round.
int short_way(int turn) {
    return ((turn + 1024) & 2047) - 1024;
}

}  // namespace

Camera Camera::between(const Camera& a, const Camera& b, float t) {
    Camera c = b;
    const auto mix = [t](float x, float y) { return x + (y - x) * t; };
    c.position = {mix(a.position.x, beside(b.position.x, a.position.x)), mix(a.position.y, b.position.y),
                  mix(a.position.z, b.position.z)};
    const float turned = a.yaw + short_way(b.yaw - a.yaw) * t,
                tilted = mix(static_cast<float>(a.pitch), static_cast<float>(b.pitch));
    c.yaw = static_cast<int>(std::floor(turned)) & 2047;
    c.yaw_part = turned - std::floor(turned);
    c.pitch = static_cast<int>(std::floor(tilted));
    c.pitch_part = tilted - std::floor(tilted);
    return c;
}

Vec3 Camera::forward() const {
    const float y = (yaw + yaw_part) * kRadians, p = (pitch + pitch_part) * kRadians;
    return {-std::sin(y) * std::cos(p), -std::cos(y) * std::cos(p), std::sin(p)};
}

Vec3 Camera::right() const {
    const float y = (yaw + yaw_part) * kRadians;
    return {std::cos(y), -std::sin(y), 0};
}

Vec3 Camera::down() const {
    const float y = (yaw + yaw_part) * kRadians, p = (pitch + pitch_part) * kRadians;
    return {std::sin(y) * std::sin(p), std::cos(y) * std::sin(p), std::cos(p)};
}

void Camera::glide_to(const std::array<int, 5>& cam_pos) {
    // x and y in tenths of a cell, the height in percent of the highest.
    target_ = Target{
        {reachable(cam_pos[0] * 25.6f), cam_pos[2] * 25.6f, -max_height * cam_pos[1] / 100}, cam_pos[3], cam_pos[4]};
}

void Camera::glide_over(float x, float y) {
    Camera there = *this;
    there.position.x = reachable(x), there.position.y = y;
    there.keep_inside();
    target_ = Target{there.position, yaw, pitch};
}

float Camera::reachable(float x) const {
    return beside(x, goes_round() ? position.x : (min_x + max_x) / 2);
}

bool Camera::glide(const Target& to) {
    const float along = goes_round() ? beside(to.position.x, position.x) : to.position.x;
    const Vec3 d{along - position.x, to.position.y - position.y, to.position.z - position.z};
    const float distance = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    const float part = distance > kGlideSpeed ? kGlideSpeed / distance : 1.0f;
    position = {position.x + d.x * part, position.y + d.y * part, position.z + d.z * part};
    const auto step = [](int turn) { return std::max(-kGlideTurn, std::min(kGlideTurn, short_way(turn))); };
    yaw = (yaw + step(to.yaw - yaw)) & 2047;
    pitch += step(to.pitch - pitch);
    return part >= 1 && short_way(to.yaw - yaw) == 0 && to.pitch == pitch;
}

void Camera::tick(const CameraInput& in) {
    if (target_ && glide(*target_)) target_.reset();

    const float angle = yaw * kRadians;
    const Vec3 ahead{-std::sin(angle), -std::cos(angle), 0}, side = right();
    const float along = kKeyMove * (in.forward - in.back), across = kKeyMove * (in.right - in.left);
    velocity_.x += ahead.x * along + side.x * across;
    velocity_.y += ahead.y * along + side.y * across;
    velocity_.z += kKeyMove * (in.down - in.up) - kWheelMove * in.wheel;
    yaw_rate_ += kLookYaw * in.look_x;
    pitch_rate_ += kLookPitch * in.look_y;

    position = {position.x + velocity_.x, position.y + velocity_.y, position.z + velocity_.z};
    yaw = (yaw + static_cast<int>(std::lround(yaw_rate_))) & 2047;
    pitch += static_cast<int>(std::lround(pitch_rate_));
    // Straight up and straight down are the ends.
    if (std::abs(pitch) > 512) {
        pitch = pitch < 0 ? -512 : 512;
        pitch_rate_ = 0;
    }

    velocity_ = {velocity_.x * (1 - kScrollDamping), velocity_.y * (1 - kScrollDamping),
                 velocity_.z * (1 - kScrollDamping)};
    yaw_rate_ *= 1 - kRotationDamping;
    pitch_rate_ *= 1 - kRotationDamping;
    keep_inside();
}

void Camera::keep_inside() {
    if (goes_round())
        position.x = beside(position.x, (min_x + max_x) / 2);
    else if (position.x < min_x || position.x > max_x)
        position.x = std::max(min_x, std::min(max_x, reachable(position.x)));
    position.y = std::max(kMinY, std::min(max_y, position.y));
    position.z = std::max(-max_height, std::min(-kLowest, position.z));
}

void CameraShake::start(const Vec3& place, const Vec3& eye, float strength) {
    // The exe's CAMERA_SHAKE_MAX and CAMERA_SHAKE_END.
    constexpr float kMost = 256, kFarthest = 4096;
    const float away = std::hypot(beside(place.x, eye.x) - eye.x, place.y - eye.y, place.z - eye.z);
    if (away > kFarthest) return;
    const float more = (std::clamp(strength, 0.0f, 1.0f) + 0.25f) * (kMost - kMost / kFarthest * away);
    strength_ = std::min(kMost, strength_ + more);
}

void CameraShake::tick() {
    if (strength_ <= 1) {
        strength_ = 0, offset_ = {};
        return;
    }
    const auto part = [&] { return static_cast<float>(dice_.next() & 0xFF) / 128 - 1; };
    offset_.x = part() * strength_, offset_.y = part() * strength_, offset_.z = part() * strength_;
    static const float kCalmer = std::pow(0.975f, 60.0f / Camera::kTicksPerSecond);
    strength_ *= kCalmer;
}

}  // namespace startopia
