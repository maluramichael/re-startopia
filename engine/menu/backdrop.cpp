#include "menu/backdrop.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>
#include <stdexcept>

#include "formats/dds.h"
#include "formats/pose.h"
#include "gfx/raster.h"

namespace startopia {

struct AvatarScene {
    Model model;
    std::map<std::string, Image> textures;
    Image sky, white;
};

namespace {

// The camera of the menu sits at the origin of the model and looks along -y, z pointing down; its focal length at
// 640x480 is the one the original passes.
constexpr float kFocal = 340;
// The original samples a pixel at its whole coordinates, Raster half a pixel further on.
constexpr float kCentre = 0.5f;
// The model file has three lamps with position and colour. How strong each one is and how much light comes from
// everywhere is fitted to the pictures of the original.
constexpr float kAmbient = 0.215f, kLamp[] = {0.34f, 0.52f, 0.29f};
// The glass of the screens is dark with a blue shine that grows down the picture, the same for every screen.
constexpr float kGlassTop = 67.5f, kGlassHeight = 350;

void set_light(const std::vector<Light>& lamps, const Vec3& p, const Vec3& n, float (&out)[3]) {
    for (float& c : out) c = kAmbient;
    const float n_length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    for (size_t i = 0; i < std::min(lamps.size(), std::size(kLamp)); ++i) {
        // Position and colour; positions are in the space of the joints, y and z reversed.
        const std::array<float, 9>& v = lamps[i].values;
        const Vec3 to{v[0] - p.x, -v[1] - p.y, -v[2] - p.z};
        const float length = std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z) * n_length;
        if (length <= 0) continue;
        const float facing = std::max(0.0f, (to.x * n.x + to.y * n.y + to.z * n.z) / length);
        for (int c = 0; c < 3; ++c) out[c] += kLamp[i] * v[5 + c] * facing;
    }
}

// The depth buffer of the card holds 1 - kNear * q: the distances of the avatar, from 16 units on, fit that way. The
// factor changes neither the picture nor the order.
constexpr float kDepthScale = 16 / kNear;

// The nebula behind everything: the original stretches it over its 640x480, here over what the window shows.
void add_sky(const AvatarScene& scene, float left, float top, float right, float bottom, std::vector<Triangle>& out) {
    const float cover = std::max({1.0f, (right - left) / 640, (bottom - top) / 480});
    RasterVertex c[4];
    for (int i = 0; i < 4; ++i) {
        const float u = i == 1 || i == 2 ? 1.0f : 0.0f, v = i >= 2 ? 1.0f : 0.0f;
        // Farthest: no depth at all. The texture ends half a texel inside, or its edges would blend into each other.
        c[i] = {320 + (u - 0.5f) * 640 * cover,
                240 + (v - 0.5f) * 480 * cover,
                0,
                1e-6f,
                (0.5f + u * (scene.sky.w - 1)) / scene.sky.w,
                (0.5f + v * (scene.sky.h - 1)) / scene.sky.h,
                {1, 1, 1}};
    }
    out.push_back({{c[0], c[1], c[2]}, &scene.sky});
    out.push_back({{c[0], c[2], c[3]}, &scene.sky});
}

// The avatar in a pose of a take.
void add_avatar(const AvatarScene& scene, const std::string& take, double frame, std::vector<Triangle>& out) {
    for (const Mesh& mesh : scene.model.meshes) {
        if (mesh.animation.joints.empty()) continue;  // the parts again, unposed
        const std::vector<Affine> joints = pose(mesh.animation, take_moment(mesh.animation, take, frame));
        for (const Submesh& s : mesh.submeshes) {
            const bool glass = s.texture == "screen.tga";
            const Image& texture = glass ? scene.white : scene.textures.at(s.texture);
            std::vector<RasterVertex> vertices(s.vertices.size());
            for (size_t i = 0; i < s.vertices.size(); ++i) {
                const Vertex& in = s.vertices[i];
                const Vec3 p = skin_point(mesh, joints, in.point), n = skin_normal(mesh, joints, in.point, in.normal);
                RasterVertex& v = vertices[i];
                // A vertex at or behind the camera keeps q 0 and takes its faces out.
                const float near = p.y < -1 ? -1 / p.y : 0;
                v.x = kSceneWidth / 2.0f + kCentre + kFocal * p.x * near;
                v.y = kSceneHeight / 2.0f + kCentre + kFocal * p.z * near;
                v.q = v.depth = near * kDepthScale;
                v.u = in.u;
                v.v = in.v;
                if (glass) {
                    const float down = std::min(1.0f, std::max(0.0f, (v.y - kGlassTop) / kGlassHeight));
                    v.light[0] = (13 + 5 * down * down) / 255;
                    v.light[1] = (13 + 6 * down * down) / 255;
                    v.light[2] = (14 + 18 * down * down) / 255;
                } else {
                    set_light(scene.model.lights, p, n, v.light);
                }
            }
            for (const Face& f : s.faces) {
                const Triangle t{{vertices[f.vertex[0]], vertices[f.vertex[1]], vertices[f.vertex[2]]}, &texture};
                if (t.v[0].q > 0 && t.v[1].q > 0 && t.v[2].q > 0) out.push_back(t);
            }
        }
    }
}

}  // namespace

Avatar::Avatar(const std::string& game_dir) {
    const std::string dir = game_dir + "/data/Avatar/";
    auto scene = std::make_shared<AvatarScene>();
    scene->model = load_ssm(read_file(dir + "avatar.SSM"));
    scene->sky = decode_dds(read_file(game_dir + "/data/Screens/backdrop texture.tga.ddt"));
    scene->sky.smaller.clear();
    scene->white = Image(1, 1);
    scene->white.px[0] = 0xFFFFFFFFu;
    for (const Mesh& mesh : scene->model.meshes) {
        if (mesh.animation.joints.empty()) continue;
        for (const Submesh& s : mesh.submeshes)
            if (s.texture != "screen.tga" && !scene->textures.count(s.texture))
                scene->textures.emplace(s.texture, decode_dds(read_file(dir + s.texture + ".ddt")));
    }
    scene_ = std::move(scene);
}

// All animated meshes carry the same takes; the first one tells.
static const Animation& first_animation(const AvatarScene& scene) {
    for (const Mesh& mesh : scene.model.meshes)
        if (!mesh.animation.joints.empty()) return mesh.animation;
    throw std::runtime_error("the avatar has no animation");
}

int Avatar::frames(const std::string& take) const {
    return static_cast<int>(take_length(first_animation(*scene_), take));
}

double Avatar::rate() const {
    return first_animation(*scene_).frame_rate;
}

std::vector<Triangle> Avatar::scene(const std::string& take, double frame, float left, float top, float right,
                                    float bottom) const {
    std::vector<Triangle> out;
    add_sky(*scene_, left, top, right, bottom, out);
    // A frame at the very end would blend back into the first one: stop on the last.
    add_avatar(*scene_, take, std::min(std::max(frame, 0.0), static_cast<double>(frames(take) - 1)), out);
    return out;
}

}  // namespace startopia
