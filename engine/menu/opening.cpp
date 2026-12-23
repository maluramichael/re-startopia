#include "menu/opening.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <stdexcept>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/pose.h"
#include "world/projection.h"

namespace startopia {
namespace {

// The port counts its steps by the pictures of the original, which a recording shows at 30 a second.
constexpr double kSteps = 30;
// The dome turns away in 512 steps while the light comes up; from 256 on the doors below it open in 320 and the lift
// rises by 640 (0x4A0BB0).
constexpr int kDome = 512, kLiftStarts = 256, kDoors = 320, kLift = 640;
constexpr int kPetals = 12;
constexpr float kDoorsBelow = 50;
constexpr double kFadeOut = 2;
constexpr float kMiddle = 512;     // the port's middle, in x and y
constexpr float kAronaAbove = 25;  // EOG_ARONA_OFFSET, over the lift's origin
constexpr size_t kWhiteLamps = 4, kGreenOnArona = 6, kOwnOnArona = 3;
constexpr double kAnimation = 30;  // frames a second, as the file says

// The places of the camera that the scene uses (0x805B58, written at 0x49FEE0), in the grid's coordinates.
struct Place {
    int yaw, pitch;
    Vec3 at;
};
constexpr Place kStart{0, 71, {512, 1300, -320}}, kNear{0, 71, {512, 804, -320}}, kCloser{0, 71, {512, 1004, -320}},
    kBadgeFar{14, 198, {604, 800, -400}}, kBadge{14, 178, {604, 700, -384}}, kAbove{0, 270, {512, 777, -515}},
    kBelow{179, -113, {675, 852, -123}};
// From when after the start of the speech it goes from one to the other (0x789EF8). Equal ones: it stands still.
struct Move {
    double at;  // seconds
    Place from, to;
};
constexpr Move kMoves[] = {
    {0, kStart, kStart},  {4.9, kStart, kCloser}, {19.68, kBadgeFar, kBadge},
    {27, kBadge, kBadge}, {30, kAbove, kAbove},   {35.5, kBelow, kNear},
    {39.8, kNear, kNear}, {43.2, kNear, kStart},  {50, kStart, kStart},
};

// CAMERA_LENS is 554, but this scene is drawn with 340 (0x4A04DA).
constexpr float kLens = 340 / Camera::kFocal;

struct Lamp {
    Vec3 at;
    std::array<float, 3> colour;
    float range;
};

// A lamp of a model whose origin lies at `at`. It has y and z the other way round than the points.
Lamp lamp_at(const Light& light, const Vec3& at, float strength) {
    const auto& v = light.values;
    return {{at.x + v[0], at.y - v[1], at.z - v[2]}, {v[5] * strength, v[6] * strength, v[7] * strength}, v[4]};
}

// As the original leaves it to Direct3D 7, see mesh_light in world/station.cpp, but without ambient light.
std::array<float, 3> lit(const Vec3& p, const Vec3& n, const std::vector<Lamp>& lamps, float brightness) {
    std::array<float, 3> light{};
    const float length = std::sqrt(dot(n, n));
    for (const Lamp& lamp : lamps) {
        const Vec3 d{lamp.at.x - p.x, lamp.at.y - p.y, lamp.at.z - p.z};
        const float distance = std::sqrt(dot(d, d));
        if (distance >= lamp.range || distance <= 0 || length <= 0) continue;
        const float facing = std::max(0.0f, dot(n, d) / (distance * length));
        for (size_t i = 0; i < 3; ++i) light[i] += facing * lamp.range / (5 * distance) * lamp.colour[i];
    }
    for (float& v : light) v = std::min(v * brightness, 1.0f);
    return light;
}

float share(double steps, int all) {
    return static_cast<float>(std::clamp(steps / all, 0.0, 1.0));
}

}  // namespace

CreditsOpening::CreditsOpening(const std::string& game_dir) {
    const std::string data = game_dir + "/data/", port = data + "Portal/", arona = data + "Arona/";
    port_ = load_ssm(read_file(port + "EndScene.SSM"));
    arona_ = load_ssm(read_file(arona + "arona.ssm"));
    for (const Mesh& mesh : arona_.meshes)
        if (!mesh.animation.joints.empty()) body_ = &mesh;
    if (!body_) throw std::runtime_error("Arona has no joints");
    for (const char* name : {"port", "floor", "portal part01", "p door L", "p door R", "p lift"})
        for (const Submesh& s : part(name).submeshes)
            textures_.emplace(s.texture, decode_dds(read_file(port + s.texture + ".ddt")));
    for (const Submesh& s : body_->submeshes)
        textures_.emplace(s.texture, decode_dds(read_file(arona + s.texture + ".ddt")));

    // Arona speaks once the lift is up and the take "stand" has come to its end.
    const double up = (kLiftStarts + kLift) / kSteps, stand = take_length(body_->animation, "stand") / kAnimation;
    speech_ = std::ceil(up / stand) * stand;
    talk_ = take_length(body_->animation, "talk") / kAnimation;
    const std::string sfx = "data/sfx/hi/sfx/";
    cues_ = {{0, Cue::kHum, sfx + "ambience/techdeck/BACKGROUNDHUM.TFA", true},
             {0, Cue::kPort, sfx + "facilities/port/StartRiser1.TFA", false},
             {kLiftStarts / kSteps, Cue::kPort, sfx + "facilities/port/Riser1.TFA", true},
             {up, Cue::kPort, sfx + "facilities/port/Locked2.TFA", false},
             {speech_, Cue::kSpeech, "data/Speech/English/general/aronaend.TFA", false}};
}

const Mesh& CreditsOpening::part(const std::string& name) const {
    for (const Mesh& mesh : port_.meshes)
        if (mesh.name == name) return mesh;
    throw std::runtime_error("the port of the credits has no " + name);
}

double CreditsOpening::risen() const {
    return kDome / kSteps;
}

double CreditsOpening::length() const {
    return speech_ + talk_ + kFadeOut;
}

float CreditsOpening::light(double seconds) const {
    return std::min(share(seconds * kSteps, kDome),
                    static_cast<float>(std::clamp((length() - seconds) / kFadeOut, 0.0, 1.0)));
}

Camera CreditsOpening::camera(double seconds) const {
    const double t = seconds - speech_;
    const Move* move = std::end(kMoves) - 1;
    while (move != kMoves && t < move->at) --move;
    float done = 0;
    if (move != std::end(kMoves) - 1 && t > move->at) {
        // Slowly off and slowly in.
        const double k = std::min(1.0, (t - move->at) / (move[1].at - move->at));
        done = static_cast<float>((1 - std::cos(k * kPi)) / 2);
    }
    const auto at = [](const Place& place) {
        Camera camera;
        camera.position = place.at, camera.yaw = place.yaw, camera.pitch = place.pitch;
        return camera;
    };
    return Camera::between(at(move->from), at(move->to), done);
}

std::vector<Triangle> CreditsOpening::scene(double seconds) const {
    std::vector<Triangle> out;
    const Camera camera = this->camera(seconds);
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    const Vec3 middle{kMiddle, kMiddle, 0};
    const float brightness = light(seconds);
    const double steps = seconds * kSteps, later = steps - kLiftStarts;
    const float below = (1 - share(later, kLift)) * kLift;
    const Vec3 stands{kMiddle, kMiddle, below - kAronaAbove};
    // The original lights a model with eight lamps at most (0x5EEEE0). Which of the twelve reach Arona is measured in a
    // recording: the four white ones of the port, one of its green ones and one of Arona's own.
    std::vector<Lamp> port_lamps, arona_lamps;
    for (size_t i = 0; i < port_.lights.size(); ++i) {
        port_lamps.push_back(lamp_at(port_.lights[i], middle, i < kWhiteLamps ? 1.0f : 1.5f));
        if (i < kWhiteLamps || i == kGreenOnArona) arona_lamps.push_back(port_lamps.back());
    }
    arona_lamps.push_back(lamp_at(arona_.lights.at(kOwnOnArona), stands, 1));

    using Move = std::function<Vec3(const Vec3&)>;
    // turned: a point or a normal around the model's origin, which lies at `at`.
    const auto draw = [&](const Mesh& mesh, const Vec3& at, const Move& turned, const std::vector<Affine>* joints) {
        for (const Submesh& s : mesh.submeshes) {
            std::vector<ViewCorner> corners;
            corners.reserve(s.vertices.size());
            for (const Vertex& v : s.vertices) {
                const Vec3 p = turned(joints ? skin_point(mesh, *joints, v.point) : mesh.points[v.point]);
                const Vec3 n = turned(joints ? skin_normal(mesh, *joints, v.point, v.normal) : v.normal);
                const Vec3 world{p.x + at.x, p.y + at.y, p.z + at.z};
                const Vec3 d{world.x - eye.x, world.y - eye.y, world.z - eye.z};
                corners.push_back({{dot(d, right) * kLens, dot(d, down) * kLens, dot(d, forward)},
                                   v.u,
                                   v.v,
                                   lit(world, n, joints ? arona_lamps : port_lamps, brightness)});
            }
            for (const Face& f : s.faces)
                clip_and_project({corners[f.vertex[0]], corners[f.vertex[1]], corners[f.vertex[2]]},
                                 &textures_.at(s.texture), out);
        }
    };
    const Move still = [](const Vec3& p) { return p; };

    draw(part("floor"), middle, still, nullptr);
    draw(part("port"), middle, still, nullptr);
    // The petals of the dome sink sideways into the floor while the whole of it turns (0x60F430).
    const float open = share(steps, kDome) * kDome * kPi / 1024, c = std::cos(open), s = std::sin(open);
    for (int i = 0; i < kPetals; ++i) {
        const float turn = open + static_cast<float>(i) * 2 * kPi / kPetals, tc = std::cos(turn), ts = std::sin(turn);
        const Move petal = [=](const Vec3& p) {
            const float x = p.x * c - p.z * s, z = p.z * c + p.x * s;
            return Vec3{x * tc + p.y * ts, p.y * tc - x * ts, z};
        };
        draw(part("portal part01"), middle, petal, nullptr);
    }
    const float aside = share(later, kDoors) * kDoors;
    draw(part("p door L"), {kMiddle - aside, kMiddle, kDoorsBelow}, still, nullptr);
    draw(part("p door R"), {kMiddle + aside, kMiddle, kDoorsBelow}, still, nullptr);
    draw(part("p lift"), {kMiddle, kMiddle, below}, still, nullptr);

    const bool talks = seconds >= speech_;
    const double frame = kAnimation * (talks ? std::min(seconds - speech_, talk_) : std::max(seconds, 0.0));
    const Animation& animation = body_->animation;
    const std::vector<Affine> joints = pose(animation, take_moment(animation, talks ? "talk" : "stand", frame));
    draw(*body_, stands, still, &joints);
    return out;
}

}  // namespace startopia
