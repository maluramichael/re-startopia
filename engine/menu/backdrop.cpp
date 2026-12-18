#include "menu/backdrop.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>

#include "formats/dds.h"
#include "formats/pose.h"
#include "gfx/raster.h"

namespace startopia {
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

struct Scene {
    Model model;
    std::map<std::string, Image> textures;
    Image sky;
};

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

// The avatar in the first pose of a take, over the nebula.
Image render(const Scene& scene, const char* take) {
    Image out(640, 480);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x)
            out.at(x, y) = scene.sky.at(x * scene.sky.w / out.w, y * scene.sky.h / out.h) | 0xFF000000u;
    Image white(1, 1);
    white.px[0] = 0xFFFFFFFFu;
    Raster raster(out);
    for (const Mesh& mesh : scene.model.meshes) {
        if (mesh.animation.joints.empty()) continue;  // the parts again, unposed
        const std::vector<Affine> joints = pose(mesh.animation, take_moment(mesh.animation, take, 0));
        for (const Submesh& s : mesh.submeshes) {
            const bool glass = s.texture == "screen.tga";
            const Image& texture = glass ? white : scene.textures.at(s.texture);
            std::vector<RasterVertex> vertices(s.vertices.size());
            for (size_t i = 0; i < s.vertices.size(); ++i) {
                const Vertex& in = s.vertices[i];
                const Vec3 p = skin_point(mesh, joints, in.point), n = skin_normal(mesh, joints, in.point, in.normal);
                RasterVertex& v = vertices[i];
                // A vertex at or behind the camera keeps q 0 and takes its faces out.
                v.q = v.depth = p.y < -1 ? -1 / p.y : 0;
                v.x = kSceneWidth / 2.0f + kCentre + kFocal * p.x * v.q;
                v.y = kSceneHeight / 2.0f + kCentre + kFocal * p.z * v.q;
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
                const RasterVertex v[3] = {vertices[f.vertex[0]], vertices[f.vertex[1]], vertices[f.vertex[2]]};
                if (v[0].q > 0 && v[1].q > 0 && v[2].q > 0) raster.triangle(v, texture);
            }
        }
    }
    return out;
}

}  // namespace

Backdrops render_backdrops(const std::string& game_dir) {
    const std::string dir = game_dir + "/data/Avatar/";
    Scene scene{load_ssm(read_file(dir + "avatar.SSM")),
                {},
                decode_dds(read_file(game_dir + "/data/Screens/backdrop texture.tga.ddt"))};
    for (const Mesh& mesh : scene.model.meshes) {
        if (mesh.animation.joints.empty()) continue;
        for (const Submesh& s : mesh.submeshes)
            if (s.texture != "screen.tga" && !scene.textures.count(s.texture))
                scene.textures.emplace(s.texture, decode_dds(read_file(dir + s.texture + ".ddt")));
    }
    return {render(scene, "rightarm1out"), render(scene, "leftarm1out"), render(scene, "rightarm2out")};
}

}  // namespace startopia
