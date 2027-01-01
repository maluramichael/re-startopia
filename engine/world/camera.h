// The game camera as the original moves it (docs/camera.md). World coordinates of the station grid: x along the ring,
// y across the tube, z pointing down. Angles count 2048 per turn.
#pragma once
#include <array>
#include <cmath>
#include <optional>

#include "formats/ssm.h"
#include "world/floor.h"

namespace startopia {

class Archive;

// The whole ring in model units. A place has an image at every turn of it; beside() gives the one nearest to another
// place.
constexpr float kRingLength = kDeckCellsAlong * 256.0f;
inline float beside(float x, float place) {
    return x + kRingLength * std::round((place - x) / kRingLength);
}

// What the player holds during one tick.
struct CameraInput {
    bool forward = false, back = false, left = false, right = false, up = false, down = false;
    int wheel = 0;                 // notches, away from the player is positive
    float look_x = 0, look_y = 0;  // mouse travel in pixels while looking around
};

class Camera {
public:
    static constexpr int kTicksPerSecond = 24;  // CAMERA_FPS
    static constexpr float kFocal = 554;        // CAMERA_LENS: pixels of a 640x480 picture, 60 degrees across

    Vec3 position{2056, 7972, -2000};  // the original starts 8 right of the middle
    int yaw = 0, pitch = 107;          // yaw 0 looks towards smaller y, a positive pitch looks down
    // Fractions of an angle unit on top of yaw and pitch: only a picture between two ticks has them.
    float yaw_part = 0, pitch_part = 0;
    // How far across and how high it may go: the sub deck's limits.
    float max_y = 7972, max_height = 2350;
    // How far along the ring: 356 short of the end of the player's last segment. A whole ring apart: round and round.
    float max_x = 3740;
    float min_x = 512;  // two cells in from the start of the first one

    // The bio deck's limits (CAMERA_BIODECK_ZRANGE lets it 100000 further back, docs/camera.md) and a place outside the
    // tube, on the way the original takes while "back" and "up" are held.
    void go_outside() {
        max_y = 7972 + 100000, max_height = 3800;
        position = {2056, 25808, -max_height};
    }

    // The limits of the bio deck (on) or of the lower decks (off); the next tick pulls the camera back inside them.
    void use_bio_limits(bool on) {
        max_y = on ? 107972.0f : 7972.0f;
        max_height = on ? 3800.0f : 2350.0f;
    }

    void tick(const CameraInput& in);
    // The script command cam_pos: glides there, five numbers as written.
    void glide_to(const std::array<int, 5>& cam_pos);
    // Glides to that place of the grid as high as it is and looking the same way; it stays inside the limits.
    void glide_over(float x, float y);
    // The image of that place along the ring that lies where the camera may go.
    float reachable(float x) const;
    bool gliding() const { return target_.has_value(); }
    // The camera a share t (0 to 1) of the way from a to b: pictures between two ticks move smoothly.
    static Camera between(const Camera& a, const Camera& b, float t);
    void archive(Archive& a);

    // Unit vectors of the view.
    Vec3 forward() const;
    Vec3 right() const;
    Vec3 down() const;

private:
    struct Target {
        Vec3 position;
        int yaw, pitch;
    };
    // One tick towards the target; true once it is reached.
    bool glide(const Target& to);
    bool goes_round() const { return max_x - min_x >= kRingLength; }
    void keep_inside();

    Vec3 velocity_{};
    float yaw_rate_ = 0, pitch_rate_ = 0;
    std::optional<Target> target_;
};

// The trembling of the picture in a starquake (the exe, 0x5C08E0 and 0x5BF880).
class CameraShake {
public:
    // Something at that place shakes the camera, by its strength (0 to 1) and how near it is.
    void start(const Vec3& place, const Vec3& eye, float strength);
    // One tick of the camera: it calms down.
    // The original does this once a picture, so on a fast computer it is over within a second.
    // assumption: 60 pictures a second, whatever this computer makes.
    void tick();
    float strength() const { return strength_; }
    // What is added to the place of the camera.
    const Vec3& offset() const { return offset_; }

private:
    float strength_ = 0;  // in model units
    Vec3 offset_{};
    LevelRandom dice_{1};  // only the picture depends on it
};

}  // namespace startopia
