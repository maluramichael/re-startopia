#include "menu/backdrop.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "formats/dds.h"
#include "formats/pose.h"
#include "formats/tga.h"
#include "gfx/raster.h"

namespace startopia {
namespace {

constexpr uint32_t kPoseFrame = 159;  // first frame of the take "fullscreenpanel"
// Extent of the flat screen in that pose: left, right, bottom, top in model units (x, z).
constexpr float kLeft = -63.14f, kRight = 66.43f, kBottom = -52.1975f, kTop = 50.2025f;
constexpr const char* kFrontJoint = "rarm01_scrn";  // holds the screen in front

// The mesh with the screens and the joint that holds the one in front.
struct Front {
    const Mesh& mesh;
    int joint;
};

Front front_screen(const Model& model) {
    for (const Mesh& mesh : model.meshes) {
        const std::vector<Joint>& joints = mesh.animation.joints;
        for (size_t j = 0; j < joints.size(); ++j)
            if (joints[j].name == kFrontJoint) return {mesh, static_cast<int>(j)};
    }
    throw std::runtime_error("the avatar model has no screen in front");
}

void draw_frame(const std::string& dir, const Glass& glass, Image& target) {
    const Model model = load_ssm(read_file(dir + "avatar.SSM"));
    const Front front = front_screen(model);
    const Mesh& mesh = front.mesh;
    const std::vector<Affine> joints = pose(mesh.animation, {kPoseFrame, kPoseFrame, 0});
    Image white(1, 1);
    white.px[0] = 0xFFFFFFFFu;
    const Image reflection = decode_dds(read_file(dir + "reflection.tga.ddt"));
    Raster raster(target);
    for (const Submesh& s : mesh.submeshes) {
        const bool screen = s.texture == "screen.tga";
        if (!screen && s.texture != "screensurroundnarm.tga") continue;
        const Image texture = screen ? white : decode_dds(read_file(dir + s.texture + ".ddt"));
        std::vector<RasterVertex> vertices(s.vertices.size());
        std::vector<bool> used(s.vertices.size());
        for (size_t i = 0; i < s.vertices.size(); ++i) {
            const Vertex& in = s.vertices[i];
            const Vec3 p = skin_point(mesh, joints, in.point), n = skin_normal(mesh, joints, in.point, in.normal);
            // The same model carries further screens and their arms; only the front frame counts.
            used[i] = mesh.animation.weights[in.point].at(0).joint == front.joint;
            RasterVertex& out = vertices[i];
            out.x = glass.x + (p.x - kLeft) * glass.w / (kRight - kLeft);
            out.y = glass.y + (kTop - p.z) * glass.h / (kTop - kBottom);
            out.depth = p.y;
            out.u = in.u;
            out.v = in.v;
            out.ru = 0.5f + n.x * 0.45f;
            out.rv = 0.5f - n.z * 0.45f;
            // Set by eye against the original: dim, a bluish light from above and a faint warm one from below.
            const float up = std::max(0.0f, n.z), down_facing = std::max(0.0f, -n.z);
            const float colour[3] = {0.2f + 0.5f * up + 0.3f * down_facing, 0.2f + 0.45f * up + 0.2f * down_facing,
                                     0.28f + 0.75f * up + 0.05f * down_facing};
            // The glass: dark, with a blue shine that grows towards the lower edge (colours of the original).
            const float down = std::min(1.0f, std::max(0.0f, (kTop - p.z) / (kTop - kBottom)));
            const float glass_colour[3] = {13 + 5 * down * down, 13 + 6 * down * down, 14 + 18 * down * down};
            for (int c = 0; c < 3; ++c) out.light[c] = screen ? glass_colour[c] / 255 : colour[c];
        }
        for (const Face& f : s.faces) {
            if (!used[f.vertex[0]] || !used[f.vertex[1]] || !used[f.vertex[2]]) continue;
            const RasterVertex v[3] = {vertices[f.vertex[0]], vertices[f.vertex[1]], vertices[f.vertex[2]]};
            raster.triangle(v, texture, screen ? nullptr : &reflection, 0.15f);
        }
    }
}

}  // namespace

Image render_backdrop(const std::string& game_dir, const Glass& glass) {
    // ponytail: the original has a sky and the station behind, drawn in 3D; here the still picture of the nebula.
    const Image sky = decode_tga(read_file(game_dir + "/data/Screens/backdrop.tga"));
    Image out(640, 480);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) out.at(x, y) = sky.at(x * sky.w / out.w, y * sky.h / out.h) | 0xFF000000u;
    draw_frame(game_dir + "/data/Avatar/", glass, out);
    return out;
}

}  // namespace startopia
