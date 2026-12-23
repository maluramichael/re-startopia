#include <algorithm>
#include <cmath>
#include <string>

#include <re/test.h>

#include "world/camera.h"

using namespace startopia;
using re::test::check;

namespace {

void run(Camera& camera, const CameraInput& in, int ticks) {
    for (int i = 0; i < ticks; ++i) camera.tick(in);
}

bool nearby(float a, float b) {
    return std::abs(a - b) < 1;
}

}  // namespace

RE_TEST(camera_keys_move_like_the_original) {
    Camera camera;
    check(camera.yaw == 0 && camera.pitch == 107, "start angles");
    const Vec3 start = camera.position;
    camera.tick(CameraInput());
    check(camera.position.x == start.x && camera.position.y == start.y && camera.position.z == start.z,
          "rests without input");

    CameraInput forward;
    forward.forward = true;
    camera.tick(forward);
    check(nearby(camera.position.y, start.y - 25) && nearby(camera.position.x, start.x), "first tick: 25 units ahead");
    run(camera, forward, 23);
    const float before = camera.position.y;
    camera.tick(forward);
    check(nearby(before - camera.position.y, 25 / 0.23f), "full speed: 25 units per 23 percent of damping");
    check(nearby(camera.position.z, start.z), "moving ahead keeps the height although the view is tilted");
    run(camera, CameraInput(), 60);
    const float rest = camera.position.y;
    camera.tick(CameraInput());
    check(nearby(camera.position.y, rest), "glides to a stop");

    Camera side;
    CameraInput right;
    right.right = true;
    side.tick(right);
    check(nearby(side.position.x, start.x + 25) && nearby(side.position.y, start.y), "right is +x at yaw 0");

    Camera zoom;
    CameraInput wheel;
    wheel.wheel = 1;
    zoom.tick(wheel);
    check(nearby(zoom.position.z, start.z - 150), "a notch away from the player: up");
    zoom = Camera();
    wheel.wheel = -1;
    zoom.tick(wheel);
    run(zoom, CameraInput(), 60);
    check(nearby(zoom.position.z, start.z + 652), "one notch towards the player: 652 units down, as in the original");
}

RE_TEST(camera_stays_inside_the_station) {
    Camera camera;
    CameraInput in;
    in.up = in.forward = in.left = true;
    run(camera, in, 200);
    check(camera.position.x == 512 && camera.position.y == 220 && camera.position.z == -2350, "one corner");
    in = CameraInput();
    in.down = in.back = in.right = true;
    run(camera, in, 200);
    check(camera.position.x == 3740 && camera.position.y == 7972 && camera.position.z == -100, "the other corner");
}

RE_TEST(camera_goes_far_outside_on_the_bio_deck) {
    Camera camera;
    camera.go_outside();
    CameraInput out;
    out.back = out.up = true;
    run(camera, out, 12 * Camera::kTicksPerSecond);
    check(camera.position.y > 38851 && camera.position.y < 107972, "12 seconds of holding do not reach the end");
    run(camera, out, 40 * Camera::kTicksPerSecond);
    check(nearby(camera.position.y, 107972) && nearby(camera.position.z, -3800),
          "7972 + CAMERA_BIODECK_ZRANGE, 3800 high");
}

RE_TEST(camera_looks_around) {
    Camera camera;
    CameraInput mouse;
    mouse.look_x = 100;  // to the right
    camera.tick(mouse);
    check(camera.yaw == 2048 - 20, "a hundred pixels right: 20 units of 2048");
    check(camera.forward().x > 0, "that turns towards +x");
    mouse = CameraInput();
    mouse.look_y = 10000;
    run(camera, mouse, 3);
    check(camera.pitch == 512 && camera.forward().z > 0.999f, "straight down is the end");

    const Camera plain;
    const Vec3 f = plain.forward(), r = plain.right(), d = plain.down();
    check(std::abs(f.x * r.x + f.y * r.y + f.z * r.z) < 1e-4f && std::abs(f.x * d.x + f.y * d.y + f.z * d.z) < 1e-4f &&
              std::abs(r.x * d.x + r.y * d.y + r.z * d.z) < 1e-4f && f.y < 0 && d.z > 0,
          "a right-angled view towards smaller y");
}

RE_TEST(camera_glides_to_cam_pos) {
    Camera camera;
    camera.glide_to({70, 90, 210, 1536, 256});  // mission 1
    camera.tick(CameraInput());
    check(camera.gliding() && camera.yaw == 2038, "turns the short way, 10 units a tick");
    run(camera, CameraInput(), 200);
    check(!camera.gliding(), "arrived");
    check(nearby(camera.position.x, 1792) && nearby(camera.position.y, 5376) && nearby(camera.position.z, -2115),
          "7 and 21 cells, 90 percent of the highest");
    check(camera.yaw == 1536 && camera.pitch == 256 && camera.forward().x > 0.7f, "looking down along the ring");
}

RE_TEST(camera_between_two_ticks_blends) {
    Camera a, b;
    b.position.x += 20;
    a.yaw = 2040;  // the short way round the zero
    b.yaw = 8;
    b.pitch = a.pitch + 10;
    const Camera half = Camera::between(a, b, 0.5f);
    check(nearby(half.position.x, a.position.x + 10), "half way along");
    check(half.yaw == 0 && half.yaw_part == 0, "half way round the zero");
    check(half.pitch == a.pitch + 5, "half way up");
    const Camera third = Camera::between(a, b, 1.0f / 3);
    check(third.yaw == 2045 && std::abs(third.yaw_part - 1.0f / 3) < 0.01f, "a part of an angle unit counts");
    check(Camera::between(a, b, 0).yaw == a.yaw && Camera::between(a, b, 1).yaw == b.yaw, "the ends are the ticks");
}

// A quake shakes the picture for some seconds, less from far away, and then it stands still again.
RE_TEST(camera_shakes_in_a_quake) {
    const Vec3 eye{2056, 7000, -1000};
    CameraShake near_by, far_off, beyond;
    near_by.start({2056, 6000, 0}, eye, 1);
    far_off.start({2056, 4000, 0}, eye, 1);
    beyond.start({2056, 1000, 4000}, eye, 1);
    check(near_by.strength() > far_off.strength() && far_off.strength() > 0 && beyond.strength() == 0, "by distance");
    check(near_by.strength() <= 256, "never more than the original's most");
    int ticks = 0;
    float most = 0;
    for (; near_by.strength() > 0 && ticks < 1000; ++ticks) {
        const float limit = near_by.strength();
        near_by.tick();
        const Vec3& by = near_by.offset();
        check(std::max({std::abs(by.x), std::abs(by.y), std::abs(by.z)}) <= limit, "within its strength");
        most = std::max(most, std::abs(by.x));
    }
    check(most > 50, "it can be seen");
    check(ticks > 2 * Camera::kTicksPerSecond && ticks < 5 * Camera::kTicksPerSecond, "for some seconds");
    check(near_by.offset().x == 0 && near_by.offset().y == 0 && near_by.offset().z == 0, "then it stands still");
}
